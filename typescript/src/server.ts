// WebSocket server exposing live Arth operation state to the dashboard.
// Streams a snapshot whenever fresh data arrives (from the broker/engine bridge).

import { WebSocketServer, WebSocket } from "ws";
import { createServer, IncomingMessage, ServerResponse } from "http";
import { normalize } from "./state";
import type { DashboardState } from "./types";

const PORT = Number(process.env.ARTH_PORT || 8787);
const SNAPSHOT_PATH = process.env.ARTH_SNAPSHOT ||
  require("path").join(__dirname, "..", "..", "data", "live", "snapshot.json");

let clients: WebSocket[] = [];
const wss = new WebSocketServer({ port: PORT, path: "/ws" });

wss.on("connection", (ws, req) => {
  clients.push(ws);
  ws.on("close", () => {
    clients = clients.filter((c) => c !== ws);
  });
  ws.send(JSON.stringify({ type: "hello", msg: "arth-dashboard stream" }));
});

// HTTP endpoint for REST fetches (same data as WS snapshot).
const http = createServer((req: IncomingMessage, res: ServerResponse) => {
  const url = req.url?.split("?")[0] || "/";
  if (url === "/health") {
    res.writeHead(200).end("ok");
    return;
  }
  if (url === "/snapshot") {
    const s = readSnapshot();
    res.writeHead(200, { "Content-Type": "application/json" });
    res.end(JSON.stringify(s));
    return;
  }
  if (url === "/" || url === "/index.html") {
    const fs = require("fs");
    try {
      const html = fs.readFileSync(
        require("path").join(__dirname, "public", "index.html"), "utf8");
      res.writeHead(200, { "Content-Type": "text/html" });
      res.end(html);
      return;
    } catch {
      res.writeHead(404).end("dashboard client not built");
      return;
    }
  }
  res.writeHead(404).end();
});

http.listen(PORT + 1, () => {
  console.log(`arth dashboard http on :${PORT + 1}`);
});

function readSnapshot(): DashboardState {
  try {
    const fs = require("fs");
    const raw = JSON.parse(fs.readFileSync(SNAPSHOT_PATH, "utf8"));
    return normalize(raw);
  } catch (e) {
    return {
      capital: 0, available: 0, exposure: 0, today_pnl: 0, gross_pnl: 0,
      trading_costs: 0, tax_provision: 0, net_after_tax: 0,
      market_open: false, kill_switch: false,
      strategies: [], positions: [], recent_fills: [], recent_roundtrips: [],
      risk: { daily_loss: 0, daily_loss_limit: 0, positions_open: 0,
              positions_limit: 20, exposure_pct: 0, max_drawdown_pct: 0,
              rejected_orders: 0 },
      equity_curve: [],
    };
  }
}

let lastMtime = 0;
setInterval(() => {
  try {
    const fs = require("fs");
    const st = fs.statSync(SNAPSHOT_PATH);
    if (st.mtimeMs !== lastMtime) {
      lastMtime = st.mtimeMs;
      const snapshot = readSnapshot();
      const msg = JSON.stringify({ type: "snapshot", data: snapshot });
      for (const c of clients) {
        if (c.readyState === WebSocket.OPEN) c.send(msg);
      }
    }
  } catch {
    /* snapshot not present yet */
  }
}, 1000);

console.log(`arth dashboard ws on :${PORT}`);
