@echo off
echo ==========================================
echo Starting Risk Management System
echo ==========================================

echo [1/3] Starting Full Docker Environment (Infra + Dashboard)...
docker-compose up -d --build
echo Waiting for containers to initialize...
timeout /t 10

echo [2/3] Starting C++ Services...
start "1. Kafka Gateway" cmd /k "cd KafkaGateway\build\Release && KafkaGateway.exe"
start "2. Data Processor" cmd /k "cd DataProcessor\build\Release && DataProcessor.exe"
start "3. MT5 Data Source" cmd /k "cd MT5GroupLister\build\Release && MT5GroupLister.exe /server:13.41.135.26:443 /login:3050 /password:MaAyK*5n /init"

echo ==========================================
echo All services launched!
echo Dashboard available at http://localhost (Frontend)
echo API available at http://localhost:8000 (Backend)
echo ==========================================
pause
