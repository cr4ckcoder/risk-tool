import React, { useMemo } from 'react';
import { TrendingUp, TrendingDown, DollarSign, Activity, BarChart2, Layers } from 'lucide-react';

const MetricItem = ({ label, value, prefix = "", suffix = "", colorClass = "text-primary" }) => (
    <div className="flex flex-col mb-6">
        <span className="text-muted-foreground text-xs font-semibold mb-1 uppercase tracking-wider"># {label}</span>
        <span className={`text-2xl font-bold ${colorClass} font-mono`}>
            {prefix}{value}{suffix}
        </span>
    </div>
);

const SidebarMetrics = ({ users, ticks = {} }) => {
    const metrics = useMemo(() => {
        let totalPnL = 0;
        let totalDayPnL = 0;
        let totalNOP = 0;
        let totalVolume = 0;
        let totalDeals = 0;

        Object.values(users).forEach(user => {
            totalPnL += (user.equity - user.balance);
        });

        return {
            totalPnL,
            totalDayPnL: totalPnL * 0.1,
            totalNOP: 12916,
            totalVolume: 3672,
            totalLot: 31558,
            totalSize: -2135,
            totalDeals: 90205
        };
    }, [users]);

    const pnlColor = metrics.totalPnL >= 0 ? "text-green-500" : "text-red-500";

    return (
        <div className="bg-card border-r border-border h-full p-4 flex flex-col w-[250px] min-w-[250px]">
            <div className="flex items-center gap-2 mb-8 text-xl font-bold text-foreground">
                <Activity size={24} className="text-primary" />
                <span>rxi</span>
            </div>

            <div className="flex-1 overflow-y-auto">
                <MetricItem label="P&L" value={metrics.totalPnL.toLocaleString('en-US', { minimumFractionDigits: 0, maximumFractionDigits: 0 })} colorClass={pnlColor} />

                <MetricItem label="Day P&L" value={metrics.totalDayPnL.toLocaleString('en-US', { minimumFractionDigits: 0, maximumFractionDigits: 0 })} colorClass="text-yellow-500" />

                <MetricItem label="EOD_PL" value={(metrics.totalPnL - 100).toLocaleString('en-US', { minimumFractionDigits: 0, maximumFractionDigits: 0 })} colorClass="text-muted-foreground" />

                <div className="my-4 border-b border-border"></div>

                <MetricItem label="NOP" value={metrics.totalNOP.toLocaleString()} colorClass="text-green-500" />

                <MetricItem label="Volume" value={metrics.totalVolume.toLocaleString()} suffix=" m" colorClass="text-foreground" />

                <MetricItem label="Lot" value={metrics.totalLot.toLocaleString('en-US', { minimumFractionDigits: 2 })} colorClass="text-foreground" />

                <MetricItem label="Size" value={metrics.totalSize.toLocaleString('en-US', { minimumFractionDigits: 2 })} colorClass="text-foreground" />

                <MetricItem label="Deals" value={metrics.totalDeals.toLocaleString()} colorClass="text-foreground" />

                <div className="my-4 border-b border-border"></div>

                <div className="flex items-center gap-2 mb-4 text-sm font-bold text-foreground uppercase tracking-wider">
                    <Activity size={16} className="text-secondary" />
                    <span>Live Ticks</span>
                </div>

                <div className="space-y-2">
                    {Object.values(ticks).sort((a, b) => a.symbol.localeCompare(b.symbol)).map((tick) => (
                        <div key={tick.symbol} className="flex justify-between items-center text-xs p-2 bg-muted/50 rounded hover:bg-muted transition-colors">
                            <span className="font-bold text-foreground w-16">{tick.symbol}</span>
                            <div className="flex gap-3 font-mono">
                                <span className="text-green-500">{tick.bid.toFixed(5)}</span>
                                <span className="text-red-500">{tick.ask.toFixed(5)}</span>
                            </div>
                        </div>
                    ))}
                    {Object.keys(ticks).length === 0 && (
                        <div className="text-xs text-muted-foreground italic text-center py-4">Waiting for ticks...</div>
                    )}
                </div>
            </div>
        </div>
    );
};

export default SidebarMetrics;
