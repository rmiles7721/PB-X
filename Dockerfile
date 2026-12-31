# PB-X for Linux.  See docs/DOCKER.md
FROM debian:trixie-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ cmake ninja-build make
COPY CMakeLists.txt /src/
COPY cmake /src/cmake
COPY src /src/src
RUN cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPBX_BUILD_TESTS=OFF && ninja -C /build && mkdir -p /out/ADDONS \
 && for p in pbx pbxd pbxcfg pbxmail pbxnews pbxtoss pbxbink pbxfreq pbxqwk pbxdiz pbxtext pbxadduser pbxdraw pbxz; do cp "$(find /build -name $p -type f -perm -u+x | head -1)" /out/ && strip /out/$p || exit 1; done \
 && cp "$(find /build -name sexyz -type f | head -1)" /out/sexyz.exe \
 && cp $(find /build/src/addons -name '*.so') /out/ADDONS/ && cp -r /src/src/addons/weather/WEATHER /src/src/addons/weather/WEATHER.SET /src/src/addons/dialup/DIALUP.SET /out/ADDONS/ && mkdir /out/ADDONS/DIALUP && cp /src/src/addons/dialup/DIALUP.INI /out/ADDONS/DIALUP/ \
 && for a in vote timebank; do A=$(echo $a | tr a-z A-Z); mkdir /out/ADDONS/$A && cp /src/src/addons/$a/*.LNG /src/src/addons/$a/$A.INI /out/ADDONS/$A/; done && cp /src/src/addons/*/*.SET /out/ADDONS/

FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl python3 tini tzdata && rm -rf /var/lib/apt/lists/* \
 && useradd -u 1000 -m pbx && mkdir /pb && chown pbx /pb
COPY --from=build /out /opt/pbx
COPY tools/docker/start.sh /opt/pbx/start.sh
ENV PATH="/opt/pbx:${PATH}" TERM=xterm
USER pbx
WORKDIR /pb
VOLUME /pb
EXPOSE 2323 2513 5022
ENTRYPOINT ["/usr/bin/tini", "--", "/opt/pbx/start.sh"]
