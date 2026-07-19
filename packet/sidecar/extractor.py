"""
STEP 7 — Retry & Recovery, dibungkus di sekitar pemanggilan yt-dlp sebagai subprocess.
Kenapa subprocess, bukan import yt-dlp sebagai library Python biasa?
- yt-dlp sendiri kadang menjalankan Deno sebagai subprocess di dalamnya untuk cipher
  n/signature. Memanggilnya sebagai CLI subprocess dari sisi kita membuat isolasi lebih
  bersih: kalau satu ekstraksi hang/crash, itu tidak membawa turun proses FastAPI utama.
- Subprocess juga otomatis "paralel" tanpa perlu mikirin GIL — tiap subprocess berjalan
  sebagai proses OS terpisah.
"""
import asyncio
import json
import logging
import random
import time
from dataclasses import dataclass
from typing import Optional
from config import Config

logger = logging.getLogger("sidecar.extractor")

class CircuitOpenError(Exception):
    """Dilempar saat circuit breaker sedang open (cooldown), supaya kita tidak
    terus menghantam yt-dlp/YouTube saat sedang banyak gagal beruntun."""
@dataclass
class StreamInfo:
    url: str
    title: str
    duration: Optional[float]
class CircuitBreaker:
    """Circuit breaker sederhana: buka setelah N kegagalan beruntun, cooldown
    sekian detik, lalu coba lagi (half-open) satu request untuk tes."""
    def __init__(self, failure_threshold: int, cooldown_seconds: float):
        self._failure_threshold = failure_threshold
        self._cooldown_seconds = cooldown_seconds
        self._consecutive_failures = 0
        self._opened_at: Optional[float] = None
        self._lock = asyncio.Lock()
    async def before_call(self):
        async with self._lock:
            if self._opened_at is None:
                return
            elapsed = time.monotonic() - self._opened_at
            if elapsed < self._cooldown_seconds:
                raise CircuitOpenError(
                    f"Circuit open, cooldown {self._cooldown_seconds - elapsed:.1f}s lagi"
                )
            # Cooldown selesai -> izinkan satu percobaan (half-open)
            logger.info("Circuit breaker half-open, mencoba satu request percobaan")
    async def record_success(self):
        async with self._lock:
            self._consecutive_failures = 0
            self._opened_at = None
    async def record_failure(self):
        async with self._lock:
            self._consecutive_failures += 1
            if self._consecutive_failures >= self._failure_threshold and self._opened_at is None:
                self._opened_at = time.monotonic()
                logger.warning("Circuit breaker OPEN setelah %d kegagalan beruntun", self._consecutive_failures,)


class Extractor:
    def __init__(self, cfg: Config):
        self._cfg = cfg
        self._semaphore = asyncio.Semaphore(cfg.MAX_CONCURRENT_EXTRACTIONS)
        self._breaker = CircuitBreaker(cfg.CB_FAILURE_THRESHOLD, cfg.CB_COOLDOWN_SECONDS)

    async def extract(self, video_id: str) -> StreamInfo:
        last_error: Optional[Exception] = None
        for attempt in range(1, self._cfg.MAX_RETRIES + 1):
            await self._breaker.before_call()
            try:
                async with self._semaphore:  # analog "worker pool slot"
                    info = await self._run_ytdlp(video_id)
                await self._breaker.record_success()
                return info
            except CircuitOpenError:
                raise  # jangan retry kalau memang lagi cooldown, langsung gagal ke caller
            except Exception as exc:  # noqa: BLE001 - kita mau tangkap semua & log detail
                last_error = exc
                await self._breaker.record_failure()
                logger.warning("Percobaan %d/%d gagal untuk video_id=%s: %s", attempt, self._cfg.MAX_RETRIES, video_id, exc,)
                if attempt < self._cfg.MAX_RETRIES:
                    delay = min( self._cfg.BACKOFF_BASE_SECONDS * (2 ** (attempt - 1)), self._cfg.BACKOFF_MAX_SECONDS,)
                    delay += random.uniform(0, delay * 0.3)  # jitter
                    await asyncio.sleep(delay)
        raise RuntimeError(f"Ekstraksi gagal setelah {self._cfg.MAX_RETRIES}x percobaan") from last_error
    async def _run_ytdlp(self, video_id: str) -> StreamInfo:
        url = f"https://www.youtube.com/watch?v={video_id}"
        cmd = [
            self._cfg.YTDLP_BINARY,
            "-f", self._cfg.AUDIO_FORMAT,
            "--no-playlist",
            "--print", "%(title)s",
            "--print", "%(duration)s",
            "-g",  # print direct URL, jangan download
            url,
        ]
        proc = await asyncio.create_subprocess_exec(
            *cmd,
            stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.PIPE,
        )
        try:
            stdout, stderr = await asyncio.wait_for(
                proc.communicate(), timeout=self._cfg.EXTRACTION_TIMEOUT_SECONDS
            )
        except asyncio.TimeoutError:
            proc.kill()
            await proc.wait()  # STEP 10 — pastikan proses zombie tidak menggantung
            raise RuntimeError(f"yt-dlp timeout setelah {self._cfg.EXTRACTION_TIMEOUT_SECONDS}s")

        if proc.returncode != 0:
            raise RuntimeError(f"yt-dlp exit code {proc.returncode}: {stderr.decode(errors='ignore')[:300]}")

        lines = stdout.decode(errors="ignore").strip().splitlines()
        if len(lines) < 3:
            raise RuntimeError(f"Output yt-dlp tidak lengkap: {lines}")

        title, duration_str, stream_url = lines[0], lines[1], lines[2]
        duration = float(duration_str) if duration_str.replace(".", "", 1).isdigit() else None

        if not stream_url.startswith("http"):
            raise RuntimeError("yt-dlp tidak mengembalikan URL valid")
        return StreamInfo(url=stream_url, title=title, duration=duration)
