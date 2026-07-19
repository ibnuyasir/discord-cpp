"""
Sidecar utama. Endpoint ini yang dipanggil dari C++ (cpp-httplib) menggantikan
STEP 1-5 lama yang langsung hit ke youtube.com.

Jalankan dengan:
    uvicorn main:app --host 127.0.0.1 --port 8787 --workers 1

Catatan soal --workers: biarkan 1 di level uvicorn, karena concurrency sudah
dikontrol di dalam (asyncio.Semaphore di Extractor). Kalau butuh scale lebih
jauh, jalankan beberapa instance proses ini di port berbeda dan taruh reverse
proxy/load balancer di depannya (pola cluster yang sudah kita bahas) -- bukan
nambah --workers di satu proses ini.
"""
import logging
import time
import uuid

from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import JSONResponse

from config import Config
from cache import TTLCache
from extractor import Extractor, CircuitOpenError

logging.basicConfig(
    level=Config.LOG_LEVEL,
    format="%(asctime)s | %(levelname)s | %(name)s | %(message)s",
)
logger = logging.getLogger("sidecar.main")

app = FastAPI(title="dpp-yt-sidecar")

cfg = Config()
extractor = Extractor(cfg)
stream_cache = TTLCache(max_entries=cfg.CACHE_MAX_ENTRIES)


@app.middleware("http")
async def request_logging_middleware(request: Request, call_next):
    """STEP 9 — Monitoring & Logging: satu baris log terstruktur per request,
    dengan request id supaya gampang di-trace kalau ada laporan bot 'stuck'."""
    request_id = str(uuid.uuid4())[:8]
    start = time.monotonic()
    response = await call_next(request)
    elapsed_ms = (time.monotonic() - start) * 1000
    logger.info(
        "req_id=%s method=%s path=%s status=%d elapsed_ms=%.1f",
        request_id, request.method, request.url.path, response.status_code, elapsed_ms,
    )
    response.headers["X-Request-Id"] = request_id
    return response


@app.get("/stream")
async def get_stream(id: str):
    """
    Kontrak response (dikonsumsi oleh cpp_client/sidecar_client.hpp):
        200 { "url": "...", "title": "...", "duration": 123.4, "cached": false }
        503 { "detail": "..." }   -> sirkuit lagi cooldown, C++ sebaiknya kasih
                                     tahu user "It take few moments. Please wait..."
        502 { "detail": "..." }   -> ekstraksi gagal setelah semua retry habis
    """
    import re
    if not id or not re.fullmatch(r'[A-Za-z0-9_-]{11}', id):
        # Validasi input dasar -- video ID YouTube itu 11 karakter alfanumerik
        # ditambah '-' dan '_' (modified Base64 for URL).
        # Sebelumnya pakai isalnum() yang SALAH menolak '-' dan '_'.
        raise HTTPException(status_code=400, detail="video id tidak valid")

    cached = stream_cache.get(id)
    if cached is not None:
        info = cached
        return JSONResponse({
            "url": info.url, "title": info.title, "duration": info.duration, "cached": True,
        })

    try:
        info = await extractor.extract(id)
    except CircuitOpenError as exc:
        # STEP 6/7 -- beri tahu caller ini kegagalan sementara, bukan video invalid
        raise HTTPException(status_code=503, detail=str(exc)) from exc
    except Exception as exc:  # noqa: BLE001
        logger.error("Ekstraksi gagal total untuk id=%s: %s", id, exc)
        raise HTTPException(status_code=502, detail="ekstraksi gagal") from exc

    stream_cache.set(id, info, ttl_seconds=cfg.STREAM_URL_CACHE_TTL_SECONDS)

    return JSONResponse({
        "url": info.url, "title": info.title, "duration": info.duration, "cached": False,
    })


@app.get("/health")
async def health():
    """STEP 9 -- dipakai monitoring eksternal & untuk cek sebelum failover ke
    instance lain kalau sidecar ini di-scale jadi banyak proses."""
    return {
        "status": "ok",
        "cache": stream_cache.stats(),
    }
