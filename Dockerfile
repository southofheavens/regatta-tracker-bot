FROM alpine:3.23.3

RUN apk add --no-cache \
    ca-certificates \
    openssl-dev \
    pkgconfig \
    git \
    build-base \
    meson \
    ninja \
    poco-dev \
    postgresql-dev \
    cmake

COPY . ./app

WORKDIR /app

RUN meson setup build --buildtype release --wipe
RUN meson compile -C build -j 1

CMD ["./build/rgt-telegram-bot"]
