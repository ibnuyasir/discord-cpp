# Base image untuk sidecar: Python + Deno (wajib untuk yt-dlp versi terbaru,
# dipakai untuk menyelesaikan cipher n/signature) + yt-dlp itu sendiri.
FROM python:3.12-slim

# Install Deno -- yt-dlp membutuhkannya sebagai JS runtime eksternal
RUN apt-get update && apt-get install -y curl unzip && \
    curl -fsSL https://deno.land/install.sh | sh && \
    mv /root/.deno/bin/deno /usr/local/bin/deno && \
    apt-get purge -y curl unzip && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY sidecar/requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY sidecar/ .

EXPOSE 8787
CMD ["uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8787"]
