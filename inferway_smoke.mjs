import https from "https";

const BASE_URL = "https://api.inferway.ai/v1";
const MODEL = "qwen/qwen4-35b-a3b-uncensored";
const CONTEXT_LENGTH = 1048576; // from GET /v1/models for this model
const MAX_RETRIES = 2;

const apiKey = process.env.INFERWAY_API_KEY;
if (!apiKey) {
  console.error("INFERWAY_API_KEY is not set. Run: $env:INFERWAY_API_KEY=\"...\"");
  process.exit(1);
}

function postJson(path, body, signal) {
  return new Promise((resolve, reject) => {
    const data = JSON.stringify(body);
    const req = https.request(
      new URL(path, BASE_URL),
      {
        method: "POST",
        headers: {
          Authorization: "Bearer " + apiKey,
          "Content-Type": "application/json",
          "Content-Length": Buffer.byteLength(data),
        },
        signal,
      },
      (res) => {
        let raw = "";
        res.on("data", (c) => (raw += c));
        res.on("end", () => resolve({ status: res.statusCode, body: raw }));
      }
    );
    req.on("error", reject);
    req.write(data);
    req.end();
  });
}

function extractErrorCode(body) {
  try {
    const json = JSON.parse(body);
    return json.error?.code ?? json.error?.message ?? String(body);
  } catch (_) {
    return String(body);
  }
}

async function runStream(attempt = 1) {
  const controller = new AbortController();
  const req = https.request(
    new URL("/chat/completions", BASE_URL),
    {
      method: "POST",
      headers: {
        Authorization: "Bearer " + apiKey,
        "Content-Type": "application/json",
      },
      signal: controller.signal,
    },
    (res) => {
      if (res.statusCode < 200 || res.statusCode >= 300) {
        let raw = "";
        res.on("data", (c) => (raw += c));
        res.on("end", () => {
          const code = extractErrorCode(raw);
          console.error(
            `REQUEST FAILED: HTTP ${res.statusCode} error code: ${code}`
          );
          if (attempt <= MAX_RETRIES) {
            console.error(`retrying (${attempt}/${MAX_RETRIES})...`);
            setTimeout(() => runStream(attempt + 1), 500 * attempt);
          } else {
            console.error("retries exhausted.");
            process.exit(1);
          }
        });
        return;
      }

      let buffer = "";
      res.on("data", (chunk) => {
        buffer += chunk.toString();
        let idx;
        while ((idx = buffer.indexOf("\n\n")) >= 0) {
          const block = buffer.slice(0, idx);
          buffer = buffer.slice(idx + 2);
          const line = block.split("\n").find((l) => l.startsWith("data: "));
          if (!line) return;
          const payload = line.slice("data: ".length).trim();
          if (payload === "[DONE]") {
            console.log("\n[stream complete]");
            return;
          }
          try {
            const json = JSON.parse(payload);
            const content =
              json.choices?.[0]?.delta?.content ?? "";
            if (content) process.stdout.write(content);
          } catch (_) {
            // ignore unparseable chunk
          }
        }
      });
      res.on("end", () => {
        if (!buffer.trim()) return;
        console.log("\n[stream ended without [DONE]]");
      });
    }
  );

  const messages = [
    { role: "system", content: "You are a helpful assistant." },
    { role: "user", content: "Say hello in one sentence." },
  ];

  const promptTokens = JSON.stringify(messages).length / 4;
  if (promptTokens > CONTEXT_LENGTH) {
    console.error(
      `prompt would exceed context_length (${CONTEXT_LENGTH}); aborting`
    );
    process.exit(1);
  }

  const body = {
    model: MODEL,
    messages,
    stream: true,
    max_tokens: 64,
  };

  req.on("error", (err) => {
    console.error("REQUEST ERROR:", err.message);
    if (attempt <= MAX_RETRIES) {
      console.error(`retrying (${attempt}/${MAX_RETRIES})...`);
      setTimeout(() => runStream(attempt + 1), 500 * attempt);
    } else {
      console.error("retries exhausted.");
      process.exit(1);
    }
  });

  req.write(JSON.stringify(body));
  req.end();
}

await runStream();
console.log();
