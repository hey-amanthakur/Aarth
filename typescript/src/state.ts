import type {
  CostBreakdown, DashboardState, EquityPoint, Fill, Position,
  RoundTrip, StrategySummary,
} from "./types";

/** Builds a DashboardState from a normalized snapshot payload. */
export function normalize(payload: any): DashboardState {
  const pnl = payload.pnl || {};
  const risk = payload.risk || {};
  const positions: Position[] = (payload.positions || []).map(normalizePosition);
  const fills: Fill[] = (payload.fills || []).map(normalizeFill);
  const roundTrips: RoundTrip[] = (payload.roundtrips || []).map(normalizeRoundTrip);
  const strategies: StrategySummary[] = (payload.strategies || []).map(normalizeStrategy);
  const equity: EquityPoint[] = (payload.equity || []).map((e: any) => ({
    ts: e.ts,
    equity: e.equity,
    cumulative_pnl: e.cumulative_pnl,
  }));

  const exposure = positions.reduce((s, p) => s + Math.abs(p.quantity * p.avg_price), 0);
  const available = Math.max(0, pnl.capital - exposure - pnl.available_buf || 0);

  return {
    capital: pnl.capital || 0,
    available,
    exposure,
    today_pnl: pnl.today_pnl || 0,
    gross_pnl: pnl.gross_pnl || 0,
    trading_costs: pnl.trading_costs || 0,
    tax_provision: pnl.tax_provision || 0,
    net_after_tax: pnl.net_after_tax || 0,
    market_open: !!payload.market_open,
    kill_switch: !!payload.kill_switch,
    strategies,
    positions,
    recent_fills: fills.slice(-20).reverse(),
    recent_roundtrips: roundTrips.slice(-25).reverse(),
    risk: {
      daily_loss: risk.daily_loss || 0,
      daily_loss_limit: risk.daily_loss_limit || 0,
      positions_open: positions.filter((p) => p.quantity !== 0).length,
      positions_limit: risk.positions_limit || 20,
      exposure_pct: pnl.capital ? (exposure / pnl.capital) * 100 : 0,
      max_drawdown_pct: risk.max_drawdown_pct || 0,
      rejected_orders: risk.rejected_orders || 0,
    },
    equity_curve: equity,
  };
}

function normalizePosition(p: any): Position {
  return {
    symbol: p.symbol,
    quantity: p.quantity,
    avg_price: p.avg_price,
    realized_pnl: p.realized_pnl,
    last_price: p.last_price ?? p.avg_price,
  };
}

function normalizeFill(f: any): Fill {
  return {
    order_id: f.order_id,
    symbol: f.symbol,
    strategy: f.strategy,
    side: f.side,
    quantity: f.quantity,
    price: f.price,
    timestamp: f.timestamp,
    turnover: f.turnover,
  };
}

function normalizeRoundTrip(t: any): RoundTrip {
  return {
    symbol: t.symbol,
    strategy: t.strategy,
    quantity: t.quantity,
    entry_price: t.entry_price,
    exit_price: t.exit_price,
    gross: t.gross,
    entry_costs: normalizeCosts(t.entry_costs),
    exit_costs: normalizeCosts(t.exit_costs),
    costs_total: t.costs_total,
    net: t.net,
    tax_provision: t.tax_provision,
    net_after_tax: t.net_after_tax,
    timestamp: t.timestamp,
  };
}

function normalizeCosts(c: any): CostBreakdown {
  return {
    brokerage: c?.brokerage ?? 0,
    stt: c?.stt ?? 0,
    exchange_fee: c?.exchange_fee ?? 0,
    sebi_fee: c?.sebi_fee ?? 0,
    stamp_duty: c?.stamp_duty ?? 0,
    gst: c?.gst ?? 0,
    slippage: c?.slippage ?? 0,
    total: c?.total ?? 0,
  };
}

function normalizeStrategy(s: any): StrategySummary {
  return {
    name: s.name,
    status: s.status ?? "STOPPED",
    pnl: s.pnl ?? 0,
    signals: s.signals ?? 0,
    trades: s.trades ?? 0,
  };
}
