-- ============================================================================
-- ARTH — seed a realistic cost-aware round-trip into the ledger.
-- Demonstrates that every trade is fully accounted (brokerage, STT, exchange,
-- SEBI, stamp, GST, slippage) and that net income clears costs + tax.
--
-- Run after schema.sql:  psql -U arth -d arth < sql/seed.sql
-- ============================================================================

BEGIN;

-- Instrument
INSERT INTO instrument(symbol,name,exchange,segment,lot_size,tick_size_paise)
VALUES ('RELIANCE','Reliance Industries','NSE','EQUITY',1,5)
ON CONFLICT (symbol) DO NOTHING;

-- Orders
INSERT INTO orders(order_id,symbol,strategy,side,order_type,quantity,expected_edge_paise,status)
VALUES ('o1','RELIANCE','momentum_v3','BUY','MARKET',100,150000,'FILLED'),
       ('o2','RELIANCE','momentum_v3','SELL','MARKET',100,150000,'FILLED')
ON CONFLICT (order_id) DO NOTHING;

-- Fills (gross notional auto-derived)
INSERT INTO fills(order_id,symbol,strategy,side,quantity,price_paise,timestamp_us)
VALUES ('o1','RELIANCE','momentum_v3','BUY',100,295100,1),
       ('o2','RELIANCE','momentum_v3','SELL',100,295400,2)
ON CONFLICT DO NOTHING;

-- Per-leg cost breakdown (₹0.10/spread example on ~₹295k turnover per leg)
INSERT INTO trade_costs(fill_id,side,brokerage_paise,stt_paise,exchange_fee_paise,
                        sebi_fee_paise,stamp_duty_paise,gst_paise,slippage_paise,total_paise,charges_version)
VALUES (1,'BUY', 2000, 0,   907, 295, 885,  606, 6150, 10843, '2026-04-01'),
       (2,'SELL',2000, 7385, 907, 295, 0,  1860, 6150, 18597, '2026-04-01')
ON CONFLICT (fill_id, side) DO NOTHING;

-- Ledger: every rupee has a source account
INSERT INTO ledger(account,symbol,order_id,fill_id,delta_paise,note) VALUES
  ('cash',      'RELIANCE','o1',1, 29510000*1, 'buy spend'),
  ('cash',      'RELIANCE','o2',2, 29540000,   'sell receive'),
  ('brokerage', 'RELIANCE','o1',1,-2000,  'brokerage buy'),
  ('brokerage', 'RELIANCE','o2',2,-2000,  'brokerage sell'),
  ('stt',       'RELIANCE','o2',2,-7385,  'stt sell'),
  ('exchange',  'RELIANCE','o1',1,-907,   'exchange fee buy'),
  ('exchange',  'RELIANCE','o2',2,-907,   'exchange fee sell'),
  ('sebi',      'RELIANCE','o1',1,-295,   'sebi buy'),
  ('sebi',      'RELIANCE','o2',2,-295,   'sebi sell'),
  ('stamp',     'RELIANCE','o1',1,-885,   'stamp buy'),
  ('gst',       'RELIANCE','o1',1,-606,   'gst buy'),
  ('gst',       'RELIANCE','o2',2,-1860,  'gst sell'),
  ('slippage',  'RELIANCE','o1',1,-6150,  'slippage buy'),
  ('slippage',  'RELIANCE','o2',2,-6150,  'slippage sell');

-- Realized FIFO round-trip
INSERT INTO round_trips(symbol,strategy,quantity,entry_fill_id,exit_fill_id,
  entry_price_paise,exit_price_paise,gross_pnl_paise,costs_paise,
  tax_provision_paise,net_after_tax_paise)
SELECT 'RELIANCE','momentum_v3',100,1,2,295100,295400,30000,
       (SELECT SUM(total_paise) FROM trade_costs WHERE fill_id IN (1,2)),
       5000,  -- provision for net income tax
       30000 - (SELECT SUM(total_paise) FROM trade_costs WHERE fill_id IN (1,2)) - 5000
ON CONFLICT DO NOTHING;

-- Platform P&L from the ledger (true audit trail)
SELECT * FROM v_platform_pnl;
SELECT symbol,strategy,quantity,gross_inr,costs_inr,net_after_tax_inr
FROM v_roundtrip_quality;

COMMIT;
