FROM ubuntu:22.04
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ libhiredis-dev curl ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /app
RUN curl -fsSL -o httplib.h https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.15.3/httplib.h
COPY main.cpp .
RUN g++ -std=c++17 -O2 -pthread main.cpp -o api -lhiredis
EXPOSE 8000
CMD ["./api"]