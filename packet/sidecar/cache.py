"""
STEP 8 — Cache.

In-memory TTL cache, cukup untuk 1 instance sidecar. Kalau nanti sidecar di-scale
jadi banyak instance (pola cluster seperti dibahas sebelumnya), ganti class ini
dengan implementasi Redis-backed tanpa perlu ubah call-site di main.py — cukup
implement method yang sama (get/set/stats).
"""
import time
import threading
from collections import OrderedDict
from typing import Optional, Any


class TTLCache:
    def __init__(self, max_entries: int):
        self._data: "OrderedDict[str, tuple[float, Any]]" = OrderedDict()
        self._lock = threading.Lock()
        self._max_entries = max_entries
        self.hits = 0
        self.misses = 0

    def get(self, key: str) -> Optional[Any]:
        with self._lock:
            entry = self._data.get(key)
            if entry is None:
                self.misses += 1
                return None
            expires_at, value = entry
            if time.monotonic() > expires_at:
                # Entry basi (expired) -> perlakukan sebagai cache miss, bukan crash
                del self._data[key]
                self.misses += 1
                return None
            # LRU touch
            self._data.move_to_end(key)
            self.hits += 1
            return value

    def set(self, key: str, value: Any, ttl_seconds: float) -> None:
        with self._lock:
            self._data[key] = (time.monotonic() + ttl_seconds, value)
            self._data.move_to_end(key)
            while len(self._data) > self._max_entries:
                self._data.popitem(last=False)  # evict yang paling lama tidak dipakai

    def stats(self) -> dict:
        with self._lock:
            total = self.hits + self.misses
            hit_rate = (self.hits / total) if total else 0.0
            return {
                "entries": len(self._data),
                "hits": self.hits,
                "misses": self.misses,
                "hit_rate": round(hit_rate, 3),
            }
