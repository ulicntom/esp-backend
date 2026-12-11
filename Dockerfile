FROM oven/bun:1

WORKDIR /app
COPY package.json bun.lock ./
RUN bun install --frozen-lockfile --production

COPY index.ts index.html ./

USER bun
EXPOSE 3000
CMD ["bun", "index.ts"]
