"""
Semua angka tuning dikumpulkan di satu tempat supaya gampang di-adjust
tanpa nyari-nyari di seluruh codebase (dan gampang di-override lewat env var
saat deploy di lingkungan yang berbeda).
"""
import os


class Config:
    # STEP 7 — Retry & Recovery
    MAX_RETRIES = int(os.getenv("YTDLP_MAX_RETRIES", 3))
    BACKOFF_BASE_SECONDS = float(os.getenv("YTDLP_BACKOFF_BASE", 0.5))
    BACKOFF_MAX_SECONDS = float(os.getenv("YTDLP_BACKOFF_MAX", 8.0))
    # Circuit breaker
    CB_FAILURE_THRESHOLD = int(os.getenv("YTDLP_CB_THRESHOLD", 5))
    CB_COOLDOWN_SECONDS = float(os.getenv("YTDLP_CB_COOLDOWN", 30.0))
    # Concurrency — analog "worker pool size"
    MAX_CONCURRENT_EXTRACTIONS = int(os.getenv("YTDLP_MAX_CONCURRENT", 4))
    EXTRACTION_TIMEOUT_SECONDS = float(os.getenv("YTDLP_TIMEOUT", 20.0))
    # STEP 8 — Cache
    STREAM_URL_CACHE_TTL_SECONDS = int(os.getenv("STREAM_CACHE_TTL", 60 * 30))  # 30 menit
    METADATA_CACHE_TTL_SECONDS = int(os.getenv("META_CACHE_TTL", 60 * 60 * 12))  # 12 jam
    CACHE_MAX_ENTRIES = int(os.getenv("CACHE_MAX_ENTRIES", 2000))
    # yt-dlp invocation
    YTDLP_BINARY = os.getenv("YTDLP_BINARY", "yt-dlp")
    AUDIO_FORMAT = os.getenv("YTDLP_AUDIO_FORMAT", "bestaudio")
    # STEP 9 — Monitoring
    LOG_LEVEL = os.getenv("SIDECAR_LOG_LEVEL", "INFO")