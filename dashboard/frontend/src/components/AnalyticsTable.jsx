import React from 'react';

import {
    Table,
    TableBody,
    TableCell,
    TableHead,
    TableHeader,
    TableRow,
    TableFooter,
} from "@/components/ui/table"
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card"

const AnalyticsTable = ({ users }) => {
    const userList = Object.values(users);

    if (userList.length === 0) {
        return <div className="p-4 text-muted-foreground">Waiting for data...</div>
    }

    // Updated P&L Calculation: P&L = (Current Equity) − (Yesterday’s Closing Equity) − (Today’s Deposits) + (Today’s Withdrawals)
    const calculatePnL = (user) => {
        const equity = user.equity || 0;
        const startEquity = user.equity_prev_day || 0;
        const deposits = user.deposit_today || 0;
        const withdrawals = user.withdrawal_today || 0;

        // If no equity data available to calculate change (or fresh account with 0 equity), return 0 or null
        // However, rule says: Exclude accounts if "No equity value available" or "No deposits and no equity"
        if (!user.equity && !user.balance) return null;

        return equity - startEquity - deposits + withdrawals;
    };

    const calculatePnLPercent = (user, pnl) => {
        const startEquity = user.equity_prev_day || 0;
        const deposits = user.deposit_today || 0;
        const withdrawals = user.withdrawal_today || 0;

        const den = startEquity + deposits - withdrawals;
        if (den === 0) return 0;
        return (pnl / den) * 100;
    };

    const totalEquity = userList.reduce((acc, u) => acc + u.equity, 0);
    const totalBalance = userList.reduce((acc, u) => acc + u.balance, 0);
    // Rough Total P&L summing individual P&Ls
    const totalPnL = userList.reduce((acc, u) => {
        const pnl = calculatePnL(u);
        return acc + (pnl || 0);
    }, 0);

    return (
        <Card className="flex flex-col h-full border-border bg-card">
            <CardHeader className="py-3 px-4 border-b border-border">
                <CardTitle className="text-sm font-medium flex items-center gap-2">
                    <span className="w-2 h-2 bg-primary rounded-full inline-block"></span>
                    Analytics
                </CardTitle>
            </CardHeader>
            <CardContent className="p-0 flex-1 overflow-auto relative scrollbar-thin">
                <Table>
                    <TableHeader className="sticky top-0 bg-card z-10 shadow-sm">
                        <TableRow className="hover:bg-transparent border-border">
                            <TableHead className="w-[300px]">Group/Login</TableHead>
                            <TableHead className="text-right">Live P&L</TableHead>
                            <TableHead className="text-right">P&L %</TableHead>
                            <TableHead className="text-right">Balance</TableHead>
                            <TableHead className="text-right">Equity</TableHead>
                            <TableHead className="text-right">Free Margin</TableHead>
                            <TableHead className="text-right">State</TableHead>
                        </TableRow>
                    </TableHeader>
                    <TableBody>
                        {userList.map(user => {
                            const pnl = calculatePnL(user);

                            // Filtering Rule: Exclude if no equity and no balance (inactive)
                            // Or if PnL is null (meaning invalid data state for calculation)
                            if (pnl === null && !user.balance && !user.equity) return null;

                            const pnlPercent = calculatePnLPercent(user, pnl || 0);
                            const pnlColor = (pnl || 0) >= 0 ? 'text-green-500' : 'text-red-500';

                            return (
                                <TableRow key={user.login} className="border-border hover:bg-muted/50">
                                    <TableCell className="font-medium">{user.login} / {user.name || 'Unknown'}</TableCell>
                                    <TableCell className={`text-right font-mono ${pnlColor}`}>{Number(pnl || 0).toFixed(2)}</TableCell>
                                    <TableCell className={`text-right font-mono ${pnlColor}`}>{Number(pnlPercent || 0).toFixed(2)}%</TableCell>
                                    <TableCell className="text-right font-mono text-green-500">{Number(user.balance || 0).toFixed(2)}</TableCell>
                                    <TableCell className="text-right font-mono">{Number(user.equity || 0).toFixed(2)}</TableCell>
                                    <TableCell className="text-right font-mono">{Number(user.margin_free || 0).toFixed(2)}</TableCell>
                                    <TableCell className="text-right text-muted-foreground">Active</TableCell>
                                </TableRow>
                            );
                        })}
                    </TableBody>
                    <TableFooter className="sticky bottom-0 bg-muted/80 backdrop-blur border-t border-border z-10">
                        <TableRow className="hover:bg-muted/80">
                            <TableCell className="font-bold">TOTAL</TableCell>
                            <TableCell className={`text-right font-bold font-mono ${totalPnL >= 0 ? 'text-green-600' : 'text-red-600'}`}>
                                {Number(totalPnL || 0).toFixed(2)}
                            </TableCell>
                            <TableCell className="text-right font-bold font-mono text-green-600">
                                {Number(totalBalance || 0).toFixed(2)}
                            </TableCell>
                            <TableCell className="text-right font-bold font-mono">
                                {Number(totalEquity || 0).toFixed(2)}
                            </TableCell>
                            <TableCell></TableCell>
                            <TableCell className="text-right text-xs text-muted-foreground">{userList.length} Accounts</TableCell>
                        </TableRow>
                    </TableFooter>
                </Table>
            </CardContent>
        </Card>
    );
};

export default AnalyticsTable;
