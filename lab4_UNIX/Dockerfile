FROM debian:bookworm-slim AS base
RUN echo 'Acquire::http::Pipeline-Depth "0"; Acquire::http::Timeout "15"; Acquire::Retries "3";' > /etc/apt/apt.conf.d/80network

FROM base AS build
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev librabbitmq-dev libmicrohttpd-dev
WORKDIR /src
COPY *.c *.h ./
RUN gcc -std=gnu11 -O2 -Wall -Wextra -Werror api.c broker.c -o api -lrabbitmq -lmicrohttpd && \
    gcc -std=gnu11 -O2 -Wall -Wextra -Werror worker.c broker.c -o worker -lrabbitmq

FROM base AS api
RUN apt-get update && apt-get install -y --no-install-recommends librabbitmq4 libmicrohttpd12 && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/api /usr/local/bin/api
USER nobody
CMD ["api"]

FROM base AS worker
RUN apt-get update && apt-get install -y --no-install-recommends librabbitmq4 && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/worker /usr/local/bin/worker
USER nobody
CMD ["worker"]
