# Optical illusion

A picture that is only there when you move. **Warning: intense flashing images.**

The page swaps two frames on every screen refresh, and each is the exact inverse of
the other. A still eye adds them up to flat grey. When your eye or the screen moves,
the two frames land on different parts of the retina, stop cancelling out, and the
picture appears. It works best at 120 FPS or more.

Everything is in `site/index.html`, with no build step and no dependencies. The picture
is drawn in the browser at the screen's exact resolution. Open the file directly to try it.

## Deploying

Build and push the image:

    docker buildx build --platform linux/amd64 -t lizlovelace/optical-illusion:latest --push .

On the server, with `docker-compose.yml` in a folder of its own:

    docker compose pull && docker compose up -d

It listens on 127.0.0.1:8090; point the reverse proxy for the subdomain at that. The
proxy has to pass the original `Host` header on (Caddy does by default), because nginx
uses it to fill in the full URLs that link previews need.

## History

Commit 2d67927 has the earlier native Linux version, the video exporter, and other
drawings (skull, eye, clawed hand) and background patterns.
