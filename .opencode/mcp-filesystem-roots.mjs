#!/usr/bin/env node
// Stdio proxy for @modelcontextprotocol/server-filesystem.
//
// The filesystem server replaces its command-line allowed directories with the
// client's MCP roots when the client supports the roots protocol. OpenCode
// exposes only the workspace directory as a root, so extra directories passed
// on the command line (the read-only references in /tmp/opencode/refs) were
// silently dropped and every access to them was denied.
//
// This proxy forwards JSON-RPC between the client and the server, but answers
// the server's `roots/list` request itself with the directories given on the
// command line. Usage:
//   node .opencode/mcp-filesystem-roots.mjs <dir> [<dir>...]

import { spawn } from "node:child_process";
import { pathToFileURL } from "node:url";
import path from "node:path";

const dirs = process.argv.slice(2).map((d) => path.resolve(d));
if (dirs.length === 0) {
  console.error("usage: mcp-filesystem-roots.mjs <dir> [<dir>...]");
  process.exit(2);
}

const server = spawn(
  "npx",
  ["-y", "@modelcontextprotocol/server-filesystem", ...dirs],
  { stdio: ["pipe", "pipe", "inherit"] },
);

const roots = {
  roots: dirs.map((d) => ({ uri: pathToFileURL(d).href, name: path.basename(d) })),
};

let pending = "";
function forward(chunk, write) {
  pending += chunk.toString("utf8");
  let nl;
  while ((nl = pending.indexOf("\n")) !== -1) {
    const line = pending.slice(0, nl);
    pending = pending.slice(nl + 1);
    if (line.trim() === "") continue;
    let msg;
    try {
      msg = JSON.parse(line);
    } catch {
      write(line + "\n");
      continue;
    }
    if (msg.method === "roots/list" && msg.id !== undefined) {
      // Answer the server ourselves instead of relaying to the client.
      server.stdin.write(
        JSON.stringify({ jsonrpc: "2.0", id: msg.id, result: roots }) + "\n",
      );
    } else {
      write(line + "\n");
    }
  }
}

process.stdin.on("data", (c) => forward(c, (l) => server.stdin.write(l)));
server.stdout.on("data", (c) => forward(c, (l) => process.stdout.write(l)));

process.stdin.on("end", () => server.stdin.end());
server.on("exit", (code) => process.exit(code ?? 0));
for (const sig of ["SIGINT", "SIGTERM"]) {
  process.on(sig, () => server.kill(sig));
}
