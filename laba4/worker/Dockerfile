FROM ubuntu:22.04
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ libhiredis-dev && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY main.cpp .
RUN g++ -std=c++17 -O2 main.cpp -o worker -lhiredis
CMD ["./worker"]