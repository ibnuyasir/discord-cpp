# DPP + yt-dlp Sidecar — Arsitektur

Desain ini menggantikan STEP 1-5 lama (custom cipher-decrypt di C++) dengan sidecar Python
yang mendelegasikan ekstraksi ke `yt-dlp` (paling aktif di-maintain saat ini). Bot C++ (DPP)
tetap jadi orchestrator: dia yang pegang voice connection, FFmpeg pipe, dan business logic
Discord command — sidecar cuma "penerjemah video ID -> direct stream URL yang valid".

## Diagram

```
Discord "/play <query>"
        │
        ▼
┌──────────────────────────────┐
│ DPP Bot (C++)                │
│ ─ cpp-httplib client         │
│ ─ Boost.Beast streamer       │
│ ─ FFmpeg pipe -> Voice       │
└───────────────┬──────────────┘
                │ GET /stream?id=xxx   (STEP 1 baru, ganti direct-hit ke youtube.com)
                ▼
┌──────────────────────────────────────────────────────────┐
│ Sidecar Service (Python, FastAPI)                        │
│                                                            │
│  ┌────────────┐   ┌───────────────────┐   ┌────────────┐ │
│  │ Cache      │◄─►│ Extraction Worker │──►│ Circuit    │ │
│  │ (TTL, LRU) │   │ Pool (semaphore-  │   │ Breaker    │ │
│  └────────────┘   │ bounded, async)   │   └────────────┘ │
│                    └─────────┬─────────┘                  │
│                              │ subprocess                 │
│                              ▼                            │
│                     yt-dlp -f bestaudio -g <url>          │
│                              │ subprocess (jika perlu)     │
│                              ▼                            │
│                     Deno (JS runtime utk cipher n/sig)     │
└──────────────────────────────┬─────────────────────────────┘
                               │ JSON { url, title, duration }
                               ▼
                    STEP 6: Validation (di sisi C++)
                               │
                    STEP 7: Retry & Recovery (jika gagal,
                    C++ retry ke sidecar / sidecar retry ke yt-dlp)
                               │
                    STEP 8-10: Cache / Monitoring / Cleanup
                    (sebagian di sidecar, sebagian di C++)
```

## Kenapa dibagi begini

- **C++ tetap pegang bagian yang dia sudah kuat**: koneksi voice Discord, streaming chunk ke
  FFmpeg (Boost.Beast). Tidak ada alasan pindahin ini ke Python.
- **Python pegang bagian yang paling butuh maintenance cepat**: ekstraksi URL. Ini bagian yang
  paling sering rusak tiap YouTube berubah, jadi taruh di tempat yang update-nya juga paling
  cepat (yt-dlp rilis rutin, tinggal `pip install -U yt-dlp`).
- **Kontrak antara keduanya cuma HTTP + JSON** — bahasa apapun di kedua sisi bisa diganti tanpa
  mengubah kontrak, selama endpoint `/stream?id=` tetap mengembalikan bentuk yang sama.

## Concurrency model

Setiap request `/stream` dieksekusi lewat `asyncio.Semaphore` yang membatasi berapa banyak
proses `yt-dlp` boleh jalan bersamaan (analog ke worker pool). Karena tiap pemanggilan yt-dlp
sudah berbentuk subprocess (dan subprocess Deno di dalamnya untuk cipher), event loop utama
FastAPI **tidak pernah blocking** menunggu hasil — dia cuma menunggu subprocess selesai secara
async. Ini yang menjawab kekhawatiran soal "single-thread bottleneck": beban berat memang
sudah otomatis terisolasi di proses terpisah dari awal.

## Yang perlu di-deploy bareng sidecar

- Python 3.10+
- `yt-dlp` (lewat pip, bukan binary bundel, supaya gampang `pip install -U yt-dlp`)
- **Deno** — wajib ada di PATH, dipakai yt-dlp untuk menyelesaikan cipher `n`/`signature` versi
  terbaru (regex-only interpreter lama sudah tidak cukup)
- `ffmpeg` tetap tinggal di sisi C++ seperti sebelumnya (tidak perlu duplikat di sidecar)

## File yang dibuat di skeleton ini

```
dpp-yt-sidecar/
├── README.md                    (dokumen ini)
├── sidecar/
│   ├── main.py                  FastAPI app + endpoint /stream, /health
│   ├── extractor.py             Wrapper subprocess yt-dlp + retry + circuit breaker
│   ├── cache.py                 TTL cache in-memory (siap diganti Redis)
│   ├── config.py                Semua angka tuning di satu tempat
│   └── requirements.txt
├── cpp_client/
│   ├── sidecar_client.hpp        Client cpp-httplib ke sidecar
│   └── sidecar_client.cpp
└── deploy/
    ├── Dockerfile                Base image Python + Deno + yt-dlp
    └── ecosystem.config.js       Contoh pm2 multi-instance (opsional, kalau tetap mau scale
                                  sidecar itu sendiri jadi banyak proses OS-level)
```
