FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential ca-certificates g++ make \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . .

# Compila el ejecutable principal y la GUI portable
# Use the repository build graph so the container cannot silently omit the
# console, batch, HTTP, logging, JSON or locale translation units.
RUN make release
RUN make gui

FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive

# Ubuntu already provides libc6 and bash; keeping the runtime dependency-free\
# avoids reinstalling core packages through a potentially stale apt mirror.

WORKDIR /app

COPY --from=builder /app/progvoraz /app/progvoraz
COPY --from=builder /app/progvoraz_gui /app/progvoraz_gui
COPY --from=builder /app/monedas.txt /app/monedas.txt
COPY --from=builder /app/stock.txt /app/stock.txt
COPY --from=builder /app/tests /app/tests
COPY --from=builder /app/docker /app/docker

CMD ["/bin/bash"]
