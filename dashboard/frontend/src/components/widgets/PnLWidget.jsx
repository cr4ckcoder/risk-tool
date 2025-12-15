import React from 'react';

const PnLWidget = ({ data }) => {
    if (!data) return <div className="card text-muted">Waiting for data...</div>;

    const { balance, equity, marginFree, login, equity_prev_day, deposit_today, withdrawal_today } = data;

    // P&L = (Current Equity) − (Yesterday’s Closing Equity) − (Today’s Deposits) + (Today’s Withdrawals)
    const startEquity = equity_prev_day || 0;
    const deposits = deposit_today || 0;
    const withdrawals = withdrawal_today || 0;

    // Fallback if no start equity data implies 0 or missing, but let's calculate simplistic PnL if needed
    // However, for consistency, we use the formula.
    const pnl = equity - startEquity - deposits + withdrawals;

    const isProfit = pnl >= 0;

    return (
        <div className="card flex flex-col gap-4">
            <div className="flex justify-between items-center border-b" style={{ borderColor: 'var(--border-color)', paddingBottom: '0.5rem' }}>
                <h3>Account: {login}</h3>
                <div style={{ fontSize: '1.5rem', fontWeight: 'bold' }} className={isProfit ? 'text-success' : 'text-danger'}>
                    {isProfit ? '+' : ''}{Number(pnl || 0).toFixed(2)}
                </div>
            </div>

            <div className="grid grid-cols-3 gap-2 mt-4 text-center">
                <div>
                    <div className="text-secondary text-xs uppercase">Balance</div>
                    <div style={{ fontSize: '1.2rem', fontWeight: 600 }}>{Number(balance || 0).toFixed(2)}</div>
                </div>
                <div>
                    <div className="text-secondary text-xs uppercase">Equity</div>
                    <div style={{ fontSize: '1.2rem', fontWeight: 600, color: 'var(--accent-primary)' }}>{Number(equity || 0).toFixed(2)}</div>
                </div>
                <div>
                    <div className="text-secondary text-xs uppercase">Free Margin</div>
                    <div>{Number(marginFree || 0).toFixed(2)}</div>
                </div>
            </div>
        </div>
    );
};

export default PnLWidget;
