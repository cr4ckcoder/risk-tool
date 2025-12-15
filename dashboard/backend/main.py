from fastapi import FastAPI, WebSocket, WebSocketDisconnect, Depends
from fastapi.middleware.cors import CORSMiddleware
from sqlalchemy.ext.asyncio import AsyncSession
from sqlalchemy import select, desc
from typing import List
from sqlalchemy import select, desc, and_
from typing import List
import asyncio
import datetime
from sqlalchemy.dialects.postgresql import insert as pg_insert 

from kafka_consumer import KafkaManager
# Assuming database.py, models.py, schemas.py are in the same directory
from database import get_db
import database # Import module for SessionLocal
import models
import schemas

app = FastAPI()

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)

kafka_manager = KafkaManager()

class ConnectionManager:
    def __init__(self):
        self.active_connections: List[WebSocket] = []

    async def connect(self, websocket: WebSocket):
        await websocket.accept()
        self.active_connections.append(websocket)

    def disconnect(self, websocket: WebSocket):
        self.active_connections.remove(websocket)

    async def broadcast(self, message: dict):
        for connection in self.active_connections:
            try:
                await connection.send_json(message)
            except:
                 # connection might be closed
                 pass

manager = ConnectionManager()

@app.on_event("startup")
async def startup_event():
    await kafka_manager.start()
    asyncio.create_task(consume_kafka())

@app.on_event("shutdown")
async def shutdown_event():
    await kafka_manager.stop()

async def consume_kafka():
    async for topic, data in kafka_manager.consume():
        # --- Logic for P&L Tracking ---
        try:
           async with database.AsyncSessionLocal() as session:
               # 1. Handle Deal for Deposits/Withdrawals
               if topic == "deal":
                   # Using standard MT5 Deal Actions: 2 = DEAL_BALANCE
                   # Assuming data contains 'action', 'profit' (amount)
                   # If 'profit' is missing, check 'price' or 'volume' based on convention? 
                   # Standard: Action 2, Profit is the amount.
                   
                   action = data.get("action")
                   profit = data.get("profit", 0.0)
                   # Fallback if profit is 0 but price is set for balance (unlikely but possible)
                   if profit == 0.0 and data.get("price", 0.0) != 0.0:
                       profit = data.get("price", 0.0)

                   if action == 2: # Balance operation
                       login = int(data.get("login"))
                       today = datetime.date.today()
                       
                       # Upsert Daily Stats
                       stmt = pg_insert(models.DailyUserStats).values(
                           login=login,
                           date=today,
                           deposit_daily=profit if profit > 0 else 0.0,
                           withdrawal_daily=abs(profit) if profit < 0 else 0.0,
                           equity_start=0.0 # Placeholder
                       ).on_conflict_do_update(
                           index_elements=['login', 'date'],
                           set_={
                               'deposit_daily': models.DailyUserStats.deposit_daily + (profit if profit > 0 else 0.0),
                               'withdrawal_daily': models.DailyUserStats.withdrawal_daily + (abs(profit) if profit < 0 else 0.0)
                           }
                       )
                       await session.execute(stmt)
                       await session.commit()
                       
               # 2. Handle User Update for Equity Start
               elif topic == "user":
                   login = int(data.get("login"))
                   equity = data.get("equity", 0.0)
                   today = datetime.date.today()
                   
                   # Check if we have an entry for today
                   result = await session.execute(select(models.DailyUserStats).where(
                       models.DailyUserStats.login == login,
                       models.DailyUserStats.date == today
                   ))
                   stat = result.scalar_one_or_none()
                   
                   if not stat:
                       # This is the FIRST update of the day (or first we've seen).
                       # Ideally, "equity_start" should be yesterday's close.
                       # Try to find last update before today.
                       last_update_res = await session.execute(select(models.UserUpdate).where(
                           models.UserUpdate.login == login,
                           models.UserUpdate.received_at < datetime.datetime.combine(today, datetime.time.min)
                       ).order_by(desc(models.UserUpdate.received_at)).limit(1))
                       last_update = last_update_res.scalar_one_or_none()
                       
                       start_eq = last_update.equity if last_update else equity # Fallback to current if new
                       
                       new_stat = models.DailyUserStats(
                           login=login, 
                           date=today,
                           equity_start=start_eq
                       )
                       session.add(new_stat)
                       await session.commit()

        except Exception as e:
            print(f"Error processing stats in main loop: {e}")

        # Broadcast to all connected clients
        # We wrap it in a structure so client knows the source topic
        msg = {
            "topic": topic,
            "data": data
        }
        print(f"Broadcasting {topic}") # Uncomment for debug
        await manager.broadcast(msg)

@app.websocket("/ws")
async def websocket_endpoint(websocket: WebSocket):
    await manager.connect(websocket)
    try:
        while True:
            # Keep alive or handle client messages if needed
            await websocket.receive_text()
    except WebSocketDisconnect:
        manager.disconnect(websocket)

@app.get("/")
def read_root():
    return {"status": "ok", "service": "risk-dashboard-backend"}

@app.get("/api/history/users/{login}", response_model=List[schemas.UserUpdateBase])
async def get_user_history(login: int, limit: int = 100, db: AsyncSession = Depends(get_db)):
    result = await db.execute(select(models.UserUpdate).where(models.UserUpdate.login == login).order_by(desc(models.UserUpdate.received_at)).limit(limit))
    return result.scalars().all()

@app.get("/api/history/deals/{login}", response_model=List[schemas.DealBase])
async def get_deal_history(login: int, limit: int = 100, db: AsyncSession = Depends(get_db)):
    result = await db.execute(select(models.Deal).where(models.Deal.login == login).order_by(desc(models.Deal.entry_at)).limit(limit))
    return result.scalars().all()

@app.get("/api/history/orders/{login}", response_model=List[schemas.OrderBase])
async def get_order_history(login: int, limit: int = 100, db: AsyncSession = Depends(get_db)):
    result = await db.execute(select(models.Order).where(models.Order.login == login).order_by(desc(models.Order.updated_at)).limit(limit))
    return result.scalars().all()

@app.get("/api/latest/user_updates", response_model=List[schemas.UserUpdateBase])
async def get_latest_user_updates(limit: int = 10, db: AsyncSession = Depends(get_db)):
    # Simple latest fetch, ideally would use DISTINCT ON (login) if we assume one per user, but for now just raw list
    result = await db.execute(select(models.UserUpdate).order_by(desc(models.UserUpdate.received_at)).limit(limit))
    users = result.scalars().all()
    
    # Enrich with Daily Stats
    if users:
         today = datetime.date.today()
         logins = [u.login for u in users]
         stats_res = await db.execute(select(models.DailyUserStats).where(
             models.DailyUserStats.login.in_(logins),
             models.DailyUserStats.date == today
         ))
         stats_map = {s.login: s for s in stats_res.scalars().all()}
         
         for u in users:
             stat = stats_map.get(u.login)
             if stat:
                 u.equity_prev_day = stat.equity_start
                 u.deposit_today = stat.deposit_daily
                 u.withdrawal_today = stat.withdrawal_daily
             else:
                 # Try to fetch yesterday's close on the fly if missing (lazy init coverage)
                 # Or just default to 0.0 as per schema
                 pass

    return users

@app.get("/api/groups", response_model=List[schemas.MT5GroupBase])
async def get_groups(db: AsyncSession = Depends(get_db)):
    print("DEBUG: Executing get_groups query...")
    result = await db.execute(select(models.MT5Group).order_by(models.MT5Group.path))
    groups = result.scalars().all()
    print(f"DEBUG: Found {len(groups)} groups")
    return groups

@app.post("/api/groups/tag/add")
async def add_group_tag(update_data: schemas.MT5GroupBase, db: AsyncSession = Depends(get_db)):
    # Fetch target group and descendants
    target_path = update_data.path
    new_tag = update_data.tag
    if not new_tag:
        return {"status": "error", "message": "Tag is empty"}

    # Find all groups to update (Self + Descendants)
    # Reverted to only support backslash separator as per user request (forward slashes are part of name)
    prefix_back = target_path + "\\\\" + "%" # SQL: LIKE 'Parent\%'
    
    print(f"DEBUG: cascading update for {target_path} using prefix {prefix_back}")
    
    query = select(models.MT5Group).where(
        (models.MT5Group.path == target_path) | 
        (models.MT5Group.path.like(prefix_back))
    )
    result = await db.execute(query)
    groups = result.scalars().all()
    print(f"DEBUG: Found {len(groups)} groups to tag")

    for group in groups:
        current_tags = set(group.tag.split(",")) if group.tag else set()
        current_tags.add(new_tag)
        # Filter out empty strings if any
        current_tags = {t for t in current_tags if t}
        group.tag = ",".join(sorted(current_tags))
    
    await db.commit()
    return {"status": "success", "updated_count": len(groups)}

@app.post("/api/groups/tag/remove")
async def remove_group_tag(update_data: schemas.MT5GroupBase, db: AsyncSession = Depends(get_db)):
    target_path = update_data.path
    tag_to_remove = update_data.tag
    
    # Escape backslash for LIKE query
    prefix_back = target_path + "\\\\" + "%"
    
    query = select(models.MT5Group).where(
        (models.MT5Group.path == target_path) | 
        (models.MT5Group.path.like(prefix_back))
    )
    result = await db.execute(query)
    groups = result.scalars().all()

    for group in groups:
        if group.tag:
            current_tags = set(group.tag.split(","))
            if tag_to_remove in current_tags:
                current_tags.remove(tag_to_remove)
                group.tag = ",".join(sorted(current_tags))
    
    await db.commit()
    return {"status": "success", "updated_count": len(groups)}

