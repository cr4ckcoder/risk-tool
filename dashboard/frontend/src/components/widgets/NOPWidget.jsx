import React from 'react';

const NOPWidget = () => {
    return (
        <div className="bg-secondary rounded-sm overflow-hidden h-full">
            <div className="p-3 border-b flex justify-between items-center">
                <h3 className="text-sm font-bold flex items-center gap-2">
                    <span style={{ width: '8px', height: '8px', background: 'var(--accent-primary)', display: 'inline-block' }}></span>
                    Exposure Details
                </h3>
            </div>
            <div className="p-4 text-muted text-center text-sm">
                <p>No exposure data available.</p>
                <p className="text-xs mt-2">Connecting to Risk Engine...</p>
            </div>
        </div>
    );
};

export default NOPWidget;
