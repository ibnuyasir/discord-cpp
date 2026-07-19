```
[ USER COMMAND: /play ]
          │
          ▼
┌────────────────────────────────────────────────────────┐
│ STEP 1: Client Request (cpp-httplib, DPP -> Sidecar)   │
│ ───► GET http://sidecar/stream?id=<video_id>           │
│ ───► (Bukan lagi hit langsung ke youtube.com)          │
└─────────────────────────┬──────────────────────────────┘
                          │
                          ▼
┌───────────────────────────────────────────────────────────┐
│ STEP 2: Cache Lookup (di sisi Sidecar)                    │
│ ───► Key: video_id                                        │
│ ───► Cache HIT?                                           │
└─────────────────────────┬─────────────────────────────────┘
                          │
            ┌─────────────┴─────────────┐
            │                           │
          (Hit)                       (Miss)
            │                           │
            ▼                           ▼
┌────────────────────────────┐     ┌───────────────────────────────┐
│ Return cached URL langsung │     │ STEP 3: Delegated Extraction  │
│ (cached=true di response)  │     │ ───► subprocess: yt-dlp -g    │
└─────────────┬──────────────┘     │ ───► yt-dlp internal panggil  │
              │                    │      Deno (JS runtime) untuk  │
              │                    │      selesaikan cipher n/sig  │
              │                    │ ───► Dilindungi Circuit       │
              │                    │      Breaker + Semaphore pool │
              │                    └───────────────┬───────────────┘
              │                                    │
              │                                    ▼
              │                    ┌───────────────────────────────┐
              │                    │ STEP 4: Response Construction │
              │                    │ ───► JSON { url, title,       │
              │                    │      duration, cached:false } │
              │                    │ ───► Simpan ke cache (STEP 8) │
              │                    └───────────────┬───────────────┘
              │                                    │
              └─────────────────┬──────────────────┘
                                │
                                ▼
┌────────────────────────────────────────────────────────┐
│ STEP 5: Dw & Stream Engine (Boost.Beast + OpenSSL)     │
│ ───► Open HTTPS Connection ke URL dari sidecar         │
│ ───► Send Header (User-Agent, Origin) + Cookie jika ada│
│ ───► Read Chunk Data Asynchronously                    │
└─────────────────────────┬──────────────────────────────┘
                          │
               (Any step 1-5 gagal?)
                          │
              ┌───────────┴───────────┐
              │                       │
           (Success)               (Failed)
              │                       │
              │                       ▼
              │        ┌──────────────────────────────────────┐
              │        │ Bot -> channel:                      │
              │        │ "It take few moments. Please wait..."│
              │        └─────────────────┬────────────────────┘
              │                          │
              │                          ▼
              │        ┌─────────────────────────────────────────────┐
              │        │ STEP 6: Validation                          │
              │        │ ───► Cek HTTP status code (200/206 only)    │
              │        │ ───► Cek Content-Type (audio/*, video/*)    │
              │        │ ───► Cek Content-Length > 0 & wajar         │
              │        │ ───► Peek beberapa byte pertama (magic      │
              │        │      number) sebelum stream ke FFmpeg       │
              │        │ ───► Jika invalid -> lempar ke STEP 7       │
              │        └─────────────────┬───────────────────────────┘
              │                          │
              │                          ▼
              │        ┌─────────────────────────────────────────────┐
              │        │ STEP 7: Retry & Recovery                    │
              │        │ ───► Exponential backoff (mis. 500ms,       │
              │        │      1s, 2s, 4s — max N percobaan)          │
              │        │ ───► Jitter agar tidak sinkron antar        │
              │        │      request paralel                        │
              │        │ ───► Retry lokal (C++) ke sidecar dulu;     │
              │        │      kalau tetap gagal, sidecar sendiri     │
              │        │      juga retry ke yt-dlp secara internal   │
              │        │ ───► Circuit breaker DUA LAPIS:             │
              │        │      (a) di sidecar, per proses ekstraksi   │
              │        │      (b) opsional di C++, per sidecar host  │
              │        │      jika multi-instance (lihat STEP 11)    │
              │        │ ───► Jika semua percobaan habis -> log      │
              │        │      error & beri notifikasi final ke bot   │
              │        └─────────────────┬───────────────────────────┘
              │                          │
              │                          ▼
              │        ┌─────────────────────────────────────────────┐
              │        │ STEP 8: Cache                               │
              │        │ ───► Key: video ID (di sidecar, STEP 2)     │
              │        │ ───► Cache metadata (title, duration) +     │
              │        │      URL stream dalam satu entry TTL        │
              │        │ ───► TTL untuk URL stream (biasanya expire  │
              │        │      dalam hitungan jam) — jangan cache     │
              │        │      URL lebih lama dari TTL asli           │
              │        │ ───► Cache hasil ekstraksi per video_id;    │
              │        │      versi cipher/base.js kini urusan       │
              │        │      internal yt-dlp, bukan lagi cache      │
              │        │      manual di sisi kita                    │
              │        │ ───► Kalau multi-instance: pertimbangkan    │
              │        │      shared cache (Redis) supaya semua      │
              │        │      instance sidecar share hit rate        │
              │        └─────────────────┬───────────────────────────┘
              │                          │
              │                          ▼
              │        ┌─────────────────────────────────────────────┐
              │        │ STEP 9: Monitoring & Logging                │
              │        │ ───► Structured log per request (request    │
              │        │      id, guild id, video id, durasi, hasil) │
              │        │ ───► Metrics: success rate, latency         │
              │        │      p50/p95, jumlah retry, cache hit rate  │
              │        │ ───► Metrics tambahan: per-instance load    │
              │        │      (CPU, jumlah ekstraksi aktif) kalau    │
              │        │      sudah multi-instance (STEP 11)         │
              │        │ ───► Alert jika error rate melewati         │
              │        │      threshold (mis. Discord webhook /      │
              │        │      Prometheus + Grafana)                  │
              │        │ ───► Simpan log level (INFO/WARN/ERROR)     │
              │        │      terpisah agar mudah di-debug           │
              │        └─────────────────┬───────────────────────────┘
              │                          │
              │                          ▼
              │        ┌─────────────────────────────────────────────┐
              │        │ STEP 10: Resource Cleanup                   │
              │        │ ───► Tutup koneksi Boost.Beast/OpenSSL      │
              │        │      (RAII, hindari socket leak)            │
              │        │ ───► Hapus file/pipe sementara FFmpeg       │
              │        │ ───► Kembalikan buffer/thread ke pool       │
              │        │ ───► Sidecar: pastikan subprocess yt-dlp/   │
              │        │      Deno yang timeout benar-benar di-kill  │
              │        │      (bukan cuma dilepas), hindari proses   │
              │        │      zombie menumpuk                        │
              │        │ ───► Update status task jadi "done"/        │
              │        │      "failed" agar tidak menggantung        │
              │        └─────────────────┬───────────────────────────┘
              │                          │
              └──────────────┬───────────┘
                             │
                             ▼
                [ FFmpeg Pipe -> DPP Voice ]


┌───────────────────────────────────────────────────────────────────┐
│ STEP 11: Horizontal Scaling (untuk banyak voice channel paralel,  │
│          skenario "clone" seperti Jockie Music)                   │
│                                                                   │
│  DPP (C++) ──► Load Balancer / Reverse Proxy (nginx)              │
│                           │                                       │
│           ┌───────────────┼───────────────┐                       │
│           ▼               ▼               ▼                       │
│      Sidecar #1        Sidecar #2     Sidecar #3                  │
│      (proses OS        (proses OS     (proses OS                  │
│      terpisah)         terpisah)      terpisah)                   │
│           │            │                  │                       │
│           └──────┬─────┴──────┬───────────┘                       │
│                  ▼             ▼                                  │
│           Shared Cache (Redis) — opsional, kalau ingin            │
│           semua instance share hasil ekstraksi yang sama          │
│                                                                   │
│  ───► Routing: round-robin default, atau guild-affinity           │
│       hashing (hash video_id / guild_id ke instance yang sama)    │
│       supaya cache hit rate tetap tinggi per instance             │
│  ───► Health check per instance (STEP 9) menentukan instance mana │
│       yang menerima traffic baru saat load balancing              │
└───────────────────────────────────────────────────────────────────┘
```

## Ringkasan perubahan dari versi sebelumnya

**STEP 1-5 (direvisi total):**
Sebelumnya STEP 1-4 berisi logika custom C++ untuk hit langsung ke YouTube, extract `ytInitialPlayerResponse`, dan decrypt cipher `n`/`signature` lewat regex manual. Bagian ini sekarang **didelegasikan seluruhnya ke sidecar** (STEP 1-4 baru): C++ cukup panggil satu endpoint HTTP, sidecar yang urus cache lookup, pemanggilan `yt-dlp` sebagai subprocess, dan `yt-dlp` sendiri yang memanggil Deno untuk menyelesaikan cipher. STEP 5 (Boost.Beast streaming) tidak berubah — dia tetap yang paling akhir men-download audio, cuma sumber URL-nya sekarang datang dari sidecar, bukan hasil decrypt manual.

**STEP 6-10 (dipertahankan, sedikit disesuaikan):**
Konsepnya sama seperti sebelumnya, cuma detail implementasinya disesuaikan supaya konsisten dengan sidecar:
- STEP 7 sekarang punya retry dua lapis (C++ ke sidecar, sidecar ke yt-dlp) dan circuit breaker independen di masing-masing lapis.
- STEP 8 cache-nya lebih sederhana karena tidak perlu lagi tracking versi `base.js` secara manual — itu sudah jadi urusan internal `yt-dlp`.
- STEP 10 menambahkan poin soal memastikan subprocess `yt-dlp`/Deno yang timeout benar-benar di-kill di sisi sidecar, bukan cuma dilepas begitu saja.

**STEP 11 (baru):**
Ditambahkan khusus untuk menjawab skenario "voice channel cloning" seperti Jockie Music — beberapa instance sidecar di belakang load balancer, dengan opsi shared cache (Redis) dan guild-affinity routing supaya cache hit rate tetap tinggi meski trafiknya tersebar ke banyak instance.