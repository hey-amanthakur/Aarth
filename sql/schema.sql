-- ============================================================================
-- ARTH Trading Platform — accounting schema (PostgreSQL)
--
-- Every order, fill, round-trip P&L, running position, and ledger entry is
-- persisted so that "net after tax" is fully auditable. All monetary columns
-- are integer PAISE (₹0.01 granularity, no float drift).
--
-- Money convention: int64 paise. 1 INR = 100 paise.
-- ============================================================================

BEGIN;

CREATE EXTENSION IF NOT EXISTS pgcrypto;

-- ---------------------------------------------------------------------------
-- Instruments
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS instrument (
    symbol         TEXT PRIMARY KEY,          -- e.g. 'RELIANCE'
    name           TEXT NOT NULL,
    exchange       TEXT NOT NULL DEFAULT 'NSE',
    segment        TEXT NOT NULL,             -- EQUITY / EQUITY_DELIVERY / FUTURES / OPTIONS
    lot_size       INT  NOT NULL DEFAULT 1,
    tick_size_paise BIGINT NOT NULL DEFAULT 5
);

-- ---------------------------------------------------------------------------
-- Orders (intent before execution)
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS orders (
    id              BIGSERIAL PRIMARY KEY,
    order_id        TEXT UNIQUE NOT NULL,     -- engine's internal order id
    symbol          TEXT NOT NULL REFERENCES instrument(symbol),
    strategy        TEXT NOT NULL,
    side            TEXT NOT NULL CHECK (side IN ('BUY','SELL')),
    order_type      TEXT NOT NULL CHECK (order_type IN ('MARKET','LIMIT')),
    quantity        BIGINT NOT NULL,
    limit_price_paise BIGINT,                 -- NULL for MARKET
    expected_edge_paise BIGINT,               -- strategy's cost-clearing edge estimate
    status          TEXT NOT NULL DEFAULT 'NEW'
                    CHECK (status IN ('PENDING','NEW','PARTIALLY_FILLED','FILLED','CANCELLED','REJECTED')),
    reject_reason   TEXT,
    requested_at    TIMESTAMPTZ NOT NULL DEFAULT now(),
    acknowledged_at TIMESTAMPTZ
);

CREATE INDEX IF NOT EXISTS idx_orders_symbol   ON orders(symbol);
CREATE INDEX IF NOT EXISTS idx_orders_strategy ON orders(strategy);
CREATE INDEX IF NOT EXISTS idx_orders_status   ON orders(status);

-- ---------------------------------------------------------------------------
-- Fills (executions against an order)
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS fills (
    id               BIGSERIAL PRIMARY KEY,
    order_id         TEXT NOT NULL REFERENCES orders(order_id),
    symbol           TEXT NOT NULL REFERENCES instrument(symbol),
    strategy         TEXT NOT NULL,
    side             TEXT NOT NULL CHECK (side IN ('BUY','SELL')),
    quantity         BIGINT NOT NULL,
    price_paise      BIGINT NOT NULL,
    timestamp_us     BIGINT NOT NULL,          -- engine microsecond clock
    gross_notional_paise BIGINT GENERATED ALWAYS AS (quantity * price_paise) STORED
);

CREATE INDEX IF NOT EXISTS idx_fills_order_id ON fills(order_id);
CREATE INDEX IF NOT EXISTS idx_fills_symbol   ON fills(symbol);

-- ---------------------------------------------------------------------------
-- Trade costs per leg (brokerage / STT / exchange / SEBI / stamp / GST / slip)
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS trade_costs (
    id               BIGSERIAL PRIMARY KEY,
    fill_id          BIGINT NOT NULL REFERENCES fills(id),
    side             TEXT NOT NULL CHECK (side IN ('BUY','SELL')),
    brokerage_paise  BIGINT NOT NULL DEFAULT 0,
    stt_paise        BIGINT NOT NULL DEFAULT 0,
    exchange_fee_paise BIGINT NOT NULL DEFAULT 0,
    sebi_fee_paise   BIGINT NOT NULL DEFAULT 0,
    stamp_duty_paise BIGINT NOT NULL DEFAULT 0,
    gst_paise        BIGINT NOT NULL DEFAULT 0,
    slippage_paise   BIGINT NOT NULL DEFAULT 0,
    total_paise      BIGINT NOT NULL,
    charges_version  TEXT NOT NULL,            -- e.g. '2026-04-01'
    CONSTRAINT unique_fill_side UNIQUE (fill_id, side)
);

-- ---------------------------------------------------------------------------
-- Finite-state machine to find realized FIFO round-trips and their P&L.
-- We keep a running position/materialized ledger below; this view exposes the
-- closed (realized) legs per symbol.
-- ---------------------------------------------------------------------------

-- ---------------------------------------------------------------------------
-- Ledger (every accounting event; append-only, immutable)
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS ledger (
    id           BIGSERIAL PRIMARY KEY,
    ts           TIMESTAMPTZ NOT NULL DEFAULT now(),
    account      TEXT NOT NULL,               -- 'cash' | 'brokerage' | 'stt' | 'exchange' | 'sebi' | 'stamp' | 'gst' | 'slippage' | 'tax_provision' | 'realized'
    symbol       TEXT,
    order_id     TEXT,
    fill_id      BIGINT,
    delta_paise  BIGINT NOT NULL,             -- +credit / -debit to this account
    note         TEXT
);

CREATE INDEX IF NOT EXISTS idx_ledger_account ON ledger(account);
CREATE INDEX IF NOT EXISTS idx_ledger_symbol  ON ledger(symbol);

-- ---------------------------------------------------------------------------
-- Positions (current open / net exposure per symbol)
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS positions (
    symbol          TEXT PRIMARY KEY REFERENCES instrument(symbol),
    strategy        TEXT NOT NULL,
    quantity        BIGINT NOT NULL,           -- net signed: +long / -short
    avg_entry_paise BIGINT NOT NULL,
    realized_pnl_paise BIGINT NOT NULL DEFAULT 0,
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT now()
);

-- ---------------------------------------------------------------------------
-- Round-trip realized P&L (cost-aware, net after tax)
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS round_trips (
    id                  BIGSERIAL PRIMARY KEY,
    symbol              TEXT NOT NULL REFERENCES instrument(symbol),
    strategy            TEXT NOT NULL,
    quantity            BIGINT NOT NULL,
    entry_fill_id       BIGINT NOT NULL REFERENCES fills(id),
    exit_fill_id        BIGINT NOT NULL REFERENCES fills(id),
    entry_price_paise   BIGINT NOT NULL,
    exit_price_paise    BIGINT NOT NULL,
    gross_pnl_paise     BIGINT NOT NULL,
    costs_paise         BIGINT NOT NULL,
    tax_provision_paise BIGINT NOT NULL DEFAULT 0,
    net_after_tax_paise BIGINT NOT NULL,
    closed_at           TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS idx_roundtrips_symbol ON round_trips(symbol);

-- ---------------------------------------------------------------------------
-- Useful views
-- ---------------------------------------------------------------------------
CREATE OR REPLACE VIEW v_roundtrip_quality AS
SELECT rt.symbol, rt.strategy,
       rt.quantity,
       rt.gross_pnl_paise / 100.0 AS gross_inr,
       rt.costs_paise    / 100.0 AS costs_inr,
       rt.net_after_tax_paise / 100.0 AS net_after_tax_inr,
       CASE WHEN rt.gross_pnl_paise <= 0 THEN 1 ELSE 0 END AS unprofitable_gross
FROM round_trips rt;

-- Overall platform health: does net edge clear costs?
CREATE OR REPLACE VIEW v_platform_pnl AS
SELECT
    (SELECT COALESCE(SUM(cash.delta_paise),0) FROM ledger cash WHERE cash.account='cash') AS cash_paise,
    (SELECT COALESCE(SUM(r.net_after_tax_paise),0) FROM round_trips r)                    AS realized_net_paise,
    (SELECT COALESCE(SUM(l.delta_paise),0)
        FROM ledger l
        WHERE l.account IN ('brokerage','stt','exchange','sebi','stamp','gst','slippage')) AS total_costs_paise,
    (SELECT COALESCE(SUM(c.delta_paise),0) FROM ledger c WHERE c.account='tax_provision')  AS tax_provision_paise;

COMMIT;
