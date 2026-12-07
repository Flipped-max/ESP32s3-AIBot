import os
import io
import wave
import time
import socket
import struct
import asyncio
import threading
import base64
import httpx
from collections import deque
from contextlib import asynccontextmanager

import cv2
import edge_tts
from fastapi import FastAPI, Request, Response
from openai import AsyncOpenAI

# ================= 1. 核心配置区 =================
# LLM 配置（支持通义千问/DeepSeek/OpenAI 等任何 OpenAI 兼容接口）
LLM_API_KEY  = os.getenv("LLM_API_KEY", "your-llm-api-key")
LLM_BASE_URL = "https://api.deepseek.com"
LLM_MODEL    = "deepseek-chat"

# STT 语音转文字配置（百度短语音识别极速版）
BAIDU_API_KEY    = os.getenv("BAIDU_API_KEY", "your-baidu-api-key")
BAIDU_SECRET_KEY = os.getenv("BAIDU_SECRET_KEY", "your-baidu-secret-key")
BAIDU_STT_URL    = "https://vop.baidu.com/pro_api"
BAIDU_DEV_PID    = 80001  # 80001 为极速版中文普通话固定编号

# TTS 音色（Edge-TTS 免费免 Key；可选 zh-CN-XiaoxiaoNeural / zh-CN-YunxiNeural）
TTS_VOICE    = "zh-CN-XiaoxiaoNeural"

# 机器人人设与多轮记忆轮数
SYSTEM_PROMPT = (
    "你是一个可爱的桌面 AI 伴侣机器人。请用自然、口语化的中文回复，"
    "每次回复严格控制在 50 字以内，不要使用任何表情符号或 Markdown 格式。"
)
MAX_HISTORY_TURNS = 6  # 记住最近 6 轮对话

# 视觉追踪配置（不需要视觉追踪时把 ENABLE_VISION 改为 False）
ENABLE_VISION  = True
CAM_STREAM_URL = "http://10.84.13.251/video"  # 改为你的 ESP32-CAM IP
S3_IP          = "10.84.13.254"               # 改为你的 ESP32-S3 IP
S3_UDP_PORT    = 8888
EMA_ALPHA      = 0.4                           # 平滑系数 (0~1)
# =================================================

llm_client = AsyncOpenAI(api_key=LLM_API_KEY, base_url=LLM_BASE_URL)
#stt_client = AsyncOpenAI(api_key=BAIDU_API_KEY, base_url=BAIDU_STT_URL)

# 多轮对话记忆队列
chat_history = deque(maxlen=MAX_HISTORY_TURNS * 2)


# ================= 2. 视觉追踪后台服务 =================
class VisionTrackerService:
    """独立后台线程：拉取 ESP32-CAM 最新帧 -> OpenCV 人脸检测 -> UDP 发给 S3"""

    def __init__(self, stream_url: str, s3_ip: str, udp_port: int):
        self.stream_url = stream_url
        self.s3_addr = (s3_ip, udp_port)
        self.running = False
        self.latest_frame = None
        self.frame_lock = threading.Lock()
        self._grab_thread = None
        self._track_thread = None

    def start(self):
        self.running = True
        self._grab_thread = threading.Thread(target=self._grab_loop, daemon=True)
        self._track_thread = threading.Thread(target=self._track_loop, daemon=True)
        self._grab_thread.start()
        self._track_thread.start()
        print(f"[VISION] 已启动追踪: {self.stream_url} -> UDP {self.s3_addr}")

    def stop(self):
        self.running = False

    def _grab_loop(self):
        """持续丢弃旧帧，消除 OpenCV 缓冲延迟"""
        cap = cv2.VideoCapture(self.stream_url)
        while self.running:
            ret, frame = cap.read()
            if ret:
                with self.frame_lock:
                    self.latest_frame = frame
            else:
                time.sleep(0.1)
                cap.release()
                cap = cv2.VideoCapture(self.stream_url)
        cap.release()

    def _track_loop(self):
        face_cascade = cv2.CascadeClassifier(
            cv2.data.haarcascades + "haarcascade_frontalface_default.xml"
        )
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        smooth_dx, smooth_dy = 0.0, 0.0

        while self.running:
            with self.frame_lock:
                frame = None if self.latest_frame is None else self.latest_frame.copy()

            if frame is None:
                time.sleep(0.03)
                continue

            h, w = frame.shape[:2]
            gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
            faces = face_cascade.detectMultiScale(
                gray, scaleFactor=1.2, minNeighbors=5, minSize=(40, 40)
            )

            if len(faces) > 0:
                x, y, fw, fh = max(faces, key=lambda b: b[2] * b[3])
                raw_dx = (x + fw // 2) - (w // 2)
                raw_dy = (y + fh // 2) - (h // 2)

                smooth_dx = EMA_ALPHA * raw_dx + (1.0 - EMA_ALPHA) * smooth_dx
                smooth_dy = EMA_ALPHA * raw_dy + (1.0 - EMA_ALPHA) * smooth_dy

                packet = struct.pack("<hhB", int(smooth_dx), int(smooth_dy), 1)
            else:
                packet = struct.pack("<hhB", 0, 0, 0)

            try:
                sock.sendto(packet, self.s3_addr)
            except OSError:
                pass

            time.sleep(0.04)  # 约 25Hz 发送频率

        sock.close()


vision_service = VisionTrackerService(CAM_STREAM_URL, S3_IP, S3_UDP_PORT)


# ================= 3. 音频处理与 AI 交互工具 =================
_baidu_token_cache = {"token": None, "expire_at": 0.0}


async def get_baidu_access_token() -> str:
    """获取并缓存百度 Access Token（有效期 30 天）"""
    now = time.time()
    if _baidu_token_cache["token"] and now < _baidu_token_cache["expire_at"]:
        return _baidu_token_cache["token"]

    url = "https://aip.baidubce.com/oauth/2.0/token"
    params = {
        "grant_type": "client_credentials",
        "client_id": BAIDU_API_KEY,
        "client_secret": BAIDU_SECRET_KEY,
    }
    async with httpx.AsyncClient(timeout=10.0) as client:
        resp = await client.post(url, params=params)
        resp.raise_for_status()
        data = resp.json()

    token = data["access_token"]
    _baidu_token_cache["token"] = token
    _baidu_token_cache["expire_at"] = now + data.get("expires_in", 2592000) - 300
    return token


async def speech_to_text(pcm_data: bytes) -> str:
    """调用百度短语音识别极速版，直接上传 16kHz 16-bit 单声道 PCM"""
    token = await get_baidu_access_token()
    payload = {
        "format": "pcm",
        "rate": 16000,
        "channel": 1,
        "cuid": "esp32_s3_aibot",
        "token": token,
        "dev_pid": BAIDU_DEV_PID,
        "speech": base64.b64encode(pcm_data).decode("utf-8"),
        "len": len(pcm_data),
    }

    async with httpx.AsyncClient(timeout=10.0) as client:
        resp = await client.post(BAIDU_STT_URL, json=payload)
        resp.raise_for_status()
        result = resp.json()

    if result.get("err_no") != 0:
        raise RuntimeError(f"百度 STT 报错 ({result.get('err_no')}): {result.get('err_msg')}")

    return result["result"][0].strip() if result.get("result") else ""


async def chat_with_llm(user_text: str) -> str:
    """带多轮上下文记忆的 LLM 对话"""
    messages = [{"role": "system", "content": SYSTEM_PROMPT}]
    messages.extend(chat_history)
    messages.append({"role": "user", "content": user_text})

    completion = await llm_client.chat.completions.create(
        model=LLM_MODEL,
        messages=messages,
        max_tokens=100,
    )
    reply_text = completion.choices[0].message.content.strip()

    # 写入多轮历史
    chat_history.append({"role": "user", "content": user_text})
    chat_history.append({"role": "assistant", "content": reply_text})
    return reply_text


async def text_to_pcm_16k(text: str) -> bytes:
    """Edge-TTS 合成 MP3 并通过 FFmpeg 管道实时转为 16kHz 16-bit 单声道 PCM"""
    communicate = edge_tts.Communicate(text, TTS_VOICE)
    mp3_bytes = bytearray()
    async for chunk in communicate.stream():
        if chunk["type"] == "audio":
            mp3_bytes.extend(chunk["data"])

    proc = await asyncio.create_subprocess_exec(
        "ffmpeg", "-hide_banner", "-loglevel", "error",
        "-f", "mp3", "-i", "pipe:0",
        "-f", "s16le", "-acodec", "pcm_s16le",
        "-ar", "16000", "-ac", "1", "pipe:1",
        stdin=asyncio.subprocess.PIPE,
        stdout=asyncio.subprocess.PIPE,
        stderr=asyncio.subprocess.PIPE,
    )
    pcm_out, err = await proc.communicate(input=bytes(mp3_bytes))
    if proc.returncode != 0:
        raise RuntimeError(f"FFmpeg 转码失败: {err.decode(errors='ignore')}")
    return pcm_out


# ================= 4. FastAPI 路由与生命周期 =================
@asynccontextmanager
async def lifespan(app: FastAPI):
    if ENABLE_VISION:
        vision_service.start()
    yield
    if ENABLE_VISION:
        vision_service.stop()


app = FastAPI(lifespan=lifespan)


@app.get("/health")
async def health_check():
    return {"status": "ok", "vision_enabled": ENABLE_VISION}


@app.post("/chat/audio")
async def chat_audio(request: Request):
    pcm_in = await request.body()
    if len(pcm_in) < 3200:  # 少于 0.1 秒的无效音频
        return Response(content=b"", status_code=400)

    print(f"[RX] 收到音频: {len(pcm_in)} 字节 ({len(pcm_in) / 32000:.2f}s)")

    try:
        # 1. STT 语音转文字
        user_text = await speech_to_text(pcm_in)
        print(f"[STT] 用户: {user_text}")

        # 2. LLM 生成回复
        if not user_text:
            reply_text = "我没听清，可以再说一遍吗？"
        else:
            reply_text = await chat_with_llm(user_text)
        print(f"[LLM] 机器人: {reply_text}")

        # 3. TTS 合成 16kHz PCM
        pcm_out = await text_to_pcm_16k(reply_text)
        print(f"[TX] 返回音频: {len(pcm_out)} 字节 ({len(pcm_out) / 32000:.2f}s)\n")
        return Response(content=pcm_out, media_type="application/octet-stream")

    except Exception as e:
        print(f"[ERR] 处理异常: {e}")
        return Response(content=b"", status_code=500)


if __name__ == "__main__":
    import uvicorn
    uvicorn.run(app, host="0.0.0.0", port=8000)