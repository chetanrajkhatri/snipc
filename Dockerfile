# ---- Build stage ----
FROM alpine:3.20 AS builder
RUN apk add --no-cache gcc musl-dev make
WORKDIR /app
COPY Makefile ./
COPY src/ ./src/
RUN make

# ---- Runtime stage ----
FROM alpine:3.20
WORKDIR /app
COPY --from=builder /app/snipc ./snipc
COPY public/ ./public/
RUN mkdir -p data

ENV PORT=8080
EXPOSE 8080

CMD ["sh", "-c", "./snipc ${PORT:-8080} data/links.db"]
