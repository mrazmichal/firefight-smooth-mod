FROM ubuntu:24.04
ARG EMSDK_VERSION=6.0.11
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -o Acquire::Retries=3 && apt-get install -y --no-install-recommends ca-certificates git python3 cmake ninja-build vorbis-tools ccache xz-utils curl && rm -rf /var/lib/apt/lists/*
ENV EMSDK=/opt/emsdk
ENV PATH=/opt/emsdk/upstream/emscripten:/opt/emsdk/upstream/bin:$PATH
RUN git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK" && "$EMSDK/emsdk" install "$EMSDK_VERSION" && "$EMSDK/emsdk" activate "$EMSDK_VERSION" && bash -c 'source "$EMSDK/emsdk_env.sh" && ln -s "$EMSDK_NODE" /usr/local/bin/node' && rm -rf "$EMSDK/.git" "$EMSDK/downloads" /root/.cache/pip && mkdir -p "$EMSDK/downloads"
RUN emcc --version && node --version && cmake --version && ninja --version && oggenc --version && ccache --version && printf 'int main(void) { return 0; }\n' > /tmp/probe.c && emcc /tmp/probe.c --use-port=sdl2 --use-port=sdl2_mixer:formats=ogg -fwasm-exceptions -o /tmp/probe.js && rm -f /tmp/probe.* && du -sh "$EMSDK"
LABEL org.opencontainers.image.source="https://github.com/mrazmichal/firefight-smooth-mod"
WORKDIR /workspace
