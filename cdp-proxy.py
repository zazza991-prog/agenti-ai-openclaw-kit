#!/usr/bin/env python3

import asyncio
import json
import logging
from urllib.parse import urlsplit

LISTEN_HOST = "0.0.0.0"
LISTEN_PORT = 9222

CHROME_HOST = "127.0.0.1"
CHROME_PORT = 9223

PUBLIC_HOST = "browser"
PUBLIC_PORT = 9222

MAX_HEADER_SIZE = 65536

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s %(levelname)s %(message)s"
)

logger = logging.getLogger("agente-cdp-proxy")


async def pipe(reader, writer):
    try:
        while True:
            data = await reader.read(65536)

            if not data:
                break

            writer.write(data)
            await writer.drain()

    except (ConnectionError, OSError):
        pass


async def handle_client(client_reader, client_writer):
    upstream_writer = None

    try:
        request_headers = await client_reader.readuntil(b"\r\n\r\n")

        if len(request_headers) > MAX_HEADER_SIZE:
            raise ValueError("Request headers too large")

        header_text = request_headers.decode("latin-1")

        lines = header_text.split("\r\n")

        request_line = lines[0]

        method, path, version = request_line.split(" ", 2)

        parsed = urlsplit(path)

        if parsed.scheme or parsed.netloc or not path.startswith("/"):
            raise ValueError("Invalid request target")

        headers = []

        websocket = False

        for line in lines[1:]:
            if not line:
                continue

            name, separator, value = line.partition(":")

            if not separator:
                raise ValueError("Malformed header")

            if name.lower() == "host":
                continue

            if name.lower() == "connection":
                if "upgrade" in value.lower():
                    websocket = True
                continue

            if name.lower() == "upgrade":
                if value.strip().lower() == "websocket":
                    websocket = True

            headers.append((name, value.strip()))

        if method not in ("GET", "PUT"):
            raise ValueError("Unsupported method")

        if not (
            path.startswith("/json")
            or path.startswith("/devtools/")
        ):
            raise ValueError("Unsupported CDP path")

        upstream_reader, upstream_writer = await asyncio.open_connection(
            CHROME_HOST,
            CHROME_PORT
        )

        outgoing = [
            request_line,
            f"Host: {CHROME_HOST}:{CHROME_PORT}"
        ]

        for name, value in headers:
            outgoing.append(f"{name}: {value}")

        if websocket:
            outgoing.append("Connection: Upgrade")
        else:
            outgoing.append("Connection: close")

        outgoing.append("")
        outgoing.append("")

        upstream_writer.write(
            "\r\n".join(outgoing).encode("latin-1")
        )

        await upstream_writer.drain()

        if websocket:
            await asyncio.gather(
                pipe(client_reader, upstream_writer),
                pipe(upstream_reader, client_writer),
                return_exceptions=True
            )

            return

        raw_response_headers = await asyncio.wait_for(
            upstream_reader.readuntil(b"\r\n\r\n"),
            timeout=10
        )

        content_length = None

        for line in raw_response_headers.decode("latin-1").split("\r\n"):
            if line.lower().startswith("content-length:"):
                content_length = int(line.split(":", 1)[1].strip())
                break

        if content_length is None:
            raise ValueError("Missing Content-Length from Chromium")

        response_body = await asyncio.wait_for(
            upstream_reader.readexactly(content_length),
            timeout=10
        )

        response = raw_response_headers + response_body

        separator = b"\r\n\r\n"

        if separator not in response:
            raise ValueError("Invalid upstream HTTP response")

        raw_headers, body = response.split(separator, 1)

        header_lines = raw_headers.decode("latin-1").split("\r\n")

        status_line = header_lines[0]

        response_headers = []

        for line in header_lines[1:]:
            if not line:
                continue

            name, _, value = line.partition(":")

            if name.lower() in (
                "content-length",
                "transfer-encoding",
                "connection"
            ):
                continue

            response_headers.append((name, value.strip()))

        if path.startswith("/json"):
            try:
                payload = json.loads(body.decode("utf-8"))

                def rewrite(value):
                    if isinstance(value, dict):
                        return {
                            key: rewrite(item)
                            for key, item in value.items()
                        }

                    if isinstance(value, list):
                        return [rewrite(item) for item in value]

                    if isinstance(value, str):
                        return value.replace(
                            f"ws://127.0.0.1:{CHROME_PORT}/",
                            f"ws://{PUBLIC_HOST}:{PUBLIC_PORT}/"
                        ).replace(
                            f"ws://localhost:{CHROME_PORT}/",
                            f"ws://{PUBLIC_HOST}:{PUBLIC_PORT}/"
                        )

                    return value

                payload = rewrite(payload)

                body = json.dumps(payload).encode("utf-8")

            except (ValueError, UnicodeDecodeError):
                pass

        outgoing_response = [status_line]

        for name, value in response_headers:
            outgoing_response.append(f"{name}: {value}")

        outgoing_response.append(f"Content-Length: {len(body)}")
        outgoing_response.append("Connection: close")
        outgoing_response.append("")
        outgoing_response.append("")

        client_writer.write(
            "\r\n".join(outgoing_response).encode("latin-1")
            + body
        )

        await client_writer.drain()

    except Exception as error:
        logger.error("CDP proxy error: %s", error)

        try:
            body = b"Bad Gateway"

            client_writer.write(
                b"HTTP/1.1 502 Bad Gateway\r\n"
                b"Content-Type: text/plain\r\n"
                + f"Content-Length: {len(body)}\r\n".encode()
                + b"Connection: close\r\n\r\n"
                + body
            )

            await client_writer.drain()

        except Exception:
            pass

    finally:
        if upstream_writer:
            upstream_writer.close()

        client_writer.close()


async def main():
    server = await asyncio.start_server(
        handle_client,
        LISTEN_HOST,
        LISTEN_PORT
    )

    logger.info(
        "agente CDP proxy listening on %s:%s",
        LISTEN_HOST,
        LISTEN_PORT
    )

    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
