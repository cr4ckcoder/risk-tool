import { useState, useEffect, useRef } from 'react'
import PnLWidget from './components/widgets/PnLWidget'
import NOPWidget from './components/widgets/NOPWidget'
import SidebarMetrics from './components/SidebarMetrics'
import AnalyticsTable from './components/AnalyticsTable'
import GroupManagerWidget from './components/widgets/GroupManagerWidget'

function App() {
  const [users, setUsers] = useState({});
  const [ticks, setTicks] = useState({});
  const [status, setStatus] = useState('Disconnected');
  const ws = useRef(null);

  useEffect(() => {
    // 1. Fetch Initial Snapshot
    const fetchInitialData = async () => {
      try {
        const response = await fetch('http://localhost:8000/api/latest/user_updates?limit=50');
        if (response.ok) {
          const data = await response.json();
          const userMap = {};
          data.forEach(user => {
            userMap[user.login] = user;
          });
          setUsers(prev => ({ ...prev, ...userMap }));
        }
      } catch (error) {
        console.error("Failed to fetch initial data:", error);
      }
    };

    fetchInitialData();

    // 2. Connect to WebSocket
    const connect = () => {
      // Assuming backend is localhost:8000
      const socket = new WebSocket('ws://localhost:8000/ws');

      socket.onopen = () => {
        console.log('Connected to WS');
        setStatus('Connected');
      };

      socket.onmessage = (event) => {
        try {
          const message = JSON.parse(event.data);
          handleMessage(message);
        } catch (e) {
          console.error("Parse error", e);
        }
      };

      socket.onclose = () => {
        console.log('Disconnected from WS');
        setStatus('Disconnected');
        // Reconnect
        setTimeout(connect, 3000);
      };

      ws.current = socket;
    }

    connect();

    return () => {
      if (ws.current) ws.current.close();
    }
  }, []);

  const [configMode, setConfigMode] = useState(false);
  const [currentView, setCurrentView] = useState('dashboard'); // 'dashboard' | 'groups'
  const [visibleWidgets, setVisibleWidgets] = useState({
    pnl: true,
    nop: true
  });

  const toggleWidget = (key) => {
    setVisibleWidgets(prev => ({ ...prev, [key]: !prev[key] }));
  };

  const handleMessage = (msg) => {
    // msg structure: { topic: "user"|"tick"..., data: {...} }
    if (msg.topic === 'user') {
      const userData = msg.data;
      setUsers(prev => ({
        ...prev,
        [userData.login]: userData
      }));
    } else if (msg.topic === 'tick') {
      const tickData = msg.data;
      // tickData: { symbol, bid, ask, last, volume }
      setTicks(prev => {
        const newTicks = { ...prev, [tickData.symbol]: tickData };
        // Optional: Limit size if too many symbols? 
        return newTicks;
      });
    }
  };

  return (
    <div className="dark flex h-screen bg-background text-foreground font-sans">
      {/* 1. Left Sidebar: Global Metrics */}
      <SidebarMetrics users={users} ticks={ticks} />

      {/* 2. Main Content Area */}
      <div className="flex-1 flex flex-col h-full overflow-hidden">
        {/* Header */}
        <header className="h-14 bg-card border-b border-border flex justify-between items-center px-4 shrink-0 shadow-sm">
          <div className="flex gap-4">
            <span className="font-bold text-muted-foreground px-2 py-1 bg-muted rounded text-xs flex items-center">SUMMARY</span>
            <span className="font-bold text-foreground px-2 py-1 flex items-center">DETAILS</span>
            <span className="font-bold text-muted-foreground px-2 py-1 bg-muted rounded text-xs flex items-center">RISK</span>
          </div>
          <div className="flex items-center gap-4">
            <div className="flex bg-muted rounded p-1">
              <button
                onClick={() => setCurrentView('dashboard')}
                className={`px-3 py-1 text-xs rounded-sm transition-all font-medium ${currentView === 'dashboard' ? 'bg-background text-foreground shadow-sm' : 'text-muted-foreground hover:text-foreground'}`}
              >
                Dash
              </button>
              <button
                onClick={() => setCurrentView('groups')}
                className={`px-3 py-1 text-xs rounded-sm transition-all font-medium ${currentView === 'groups' ? 'bg-background text-foreground shadow-sm' : 'text-muted-foreground hover:text-foreground'}`}
              >
                Groups
              </button>
            </div>
            <span className="text-muted-foreground text-xs font-mono">Today 2025.12.08</span>
            <div className={`w-2 h-2 rounded-full ${status === 'Connected' ? 'bg-green-500 shadow-[0_0_8px_rgba(34,197,94,0.5)]' : 'bg-red-500'}`}></div>
            <button
              onClick={() => setConfigMode(!configMode)}
              className="bg-primary text-primary-foreground px-3 py-1.5 rounded text-xs hover:bg-primary/90 transition-colors font-medium"
            >
              {configMode ? 'Done' : 'Customize'}
            </button>
          </div>
        </header>

        {/* Main Content Area - Fixed viewport */}
        <main className="flex-1 overflow-hidden relative bg-background/50 p-2">
          {currentView === 'dashboard' ? (
            <div className="h-full overflow-y-auto">
              <div style={{
                display: 'grid',
                gridTemplateColumns: '70% 30%', /* Adjusted generic ratio */
                gridTemplateRows: 'minmax(0, 1fr) minmax(0, 1fr)', /* Let it grow */
                gap: '0.5rem',
                height: '100%',
                paddingBottom: '2rem'
              }}>
                {/* Top Left: Analytics Table */}
                {visibleWidgets.pnl && (
                  <div style={{ gridRow: '1 / -1', gridColumn: '1' }}>
                    <AnalyticsTable users={users} />
                  </div>
                )}

                {/* Top Right: Chart Placeholder -> PnLWidget? or NOP? */}
                {/* The prompt implied NOPWidget and PnLWidget are used. */}
                {/* Let's put NOPWidget in top right */}
                {visibleWidgets.nop && (
                  <div className="h-full">
                    <NOPWidget />
                  </div>
                )}

                {/* Bottom Right: Placeholder Chart */}
                <div className="bg-card p-4 rounded-lg border border-border h-full flex flex-col">
                  <h3 className="text-sm font-bold mb-2 text-foreground">P&L Details</h3>
                  <div className="flex-1 border border-dashed border-muted flex items-center justify-center text-muted-foreground text-xs">
                    Chart Area
                  </div>
                </div>

              </div>
            </div>
          ) : (
            <div className="h-full overflow-hidden">
              {/* Group Widget View */}
              <GroupManagerWidget />
            </div>
          )}
        </main>
      </div>
    </div>
  )
}

export default App
