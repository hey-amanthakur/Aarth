// Domain types shared between API and dashboard state.

export type Side = "BUY" | "SELL";
export type OrderStatus = "PENDING" | "NEW" | "PARTIALLY_FILLED" | "FILLED" | "CANCELLED" | "REJECTED";

export interface Position {
  symbol: string;
  quantity: number;          // +long / -short
  avg_price: number;         // rupees
  realized_pnl: number;      // rupees
  last_price: number;
}

export interface Order {
  id: number;
  symbol: string;
  strategy: string;
  side: Side;
  type: string;
  quantity: number;
  limit_price?: number;
  status: OrderStatus;
  filled_qty: number;
  expected_edge?: number;
  requested_at: string;
  acknowledged_at?: string;
}

export interface Fill {
  order_id: number;
  symbol: string;
  strategy: string;
  side: Side;
  quantity: number;
  price: number;             // rupees
  timestamp: string;
  turnover: number;
}

export interface CostBreakdown {
  brokerage: number;
  stt: number;
  exchange_fee: number;
  sebi_fee: number;
  stamp_duty: number;
  gst: number;
  slippage: number;
  total: number;
}

export interface RoundTrip {
  symbol: string;
  strategy: string;
  quantity: number;
  entry_price: number;
  exit_price: number;
  gross: number;
  entry_costs: CostBreakdown;
  exit_costs: CostBreakdown;
  costs_total: number;
  net: number;
  tax_provision: number;
  net_after_tax: number;
  timestamp: string;
}

export interface EquityPoint {
  ts: number;
  equity: number;            // rupees
  cumulative_pnl: number;
}

export interface DashboardState {
  capital: number;
  available: number;
  exposure: number;
  today_pnl: number;
  gross_pnl: number;
  trading_costs: number;
  tax_provision: number;
  net_after_tax: number;
  market_open: boolean;
  kill_switch: boolean;
  strategies: StrategySummary[];
  positions: Position[];
  recent_fills: Fill[];
  recent_roundtrips: RoundTrip[];
  risk: RiskSummary;
  equity_curve: EquityPoint[];
}

export interface StrategySummary {
  name: string;
  status: "ACTIVE" | "PAUSED" | "STOPPED";
  pnl: number;
  signals: number;
  trades: number;
}

export interface RiskSummary {
  daily_loss: number;
  daily_loss_limit: number;
  positions_open: number;
  positions_limit: number;
  exposure_pct: number;
  max_drawdown_pct: number;
  rejected_orders: number;
}
