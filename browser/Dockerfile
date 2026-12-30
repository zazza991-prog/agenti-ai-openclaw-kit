FROM debian:bookworm-slim

ENV DEBIAN_FRONTEND=noninteractive
ENV DISPLAY=:99

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
    chromium \
    xvfb \
    openbox \
    x11vnc \
    novnc \
    websockify \
    python3 \
    ca-certificates \
    tini \
    && rm -rf /var/lib/apt/lists/*

RUN useradd -m -u 1000 -s /bin/bash agente \
    && mkdir -p /data/chromium \
    && chown -R agente:agente /data

COPY start.sh /usr/local/bin/start-browser
COPY cdp-proxy.py /usr/local/bin/cdp-proxy.py

RUN chmod 755 \
    /usr/local/bin/start-browser \
    /usr/local/bin/cdp-proxy.py

USER agente

EXPOSE 9222 6080

ENTRYPOINT ["/usr/bin/tini", "--"]

CMD ["/usr/local/bin/start-browser"]
