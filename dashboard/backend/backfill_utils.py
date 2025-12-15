import asyncio
import datetime
from sqlalchemy import select, desc
from database import AsyncSessionLocal
import models

async def backfill_stats():
    async with AsyncSessionLocal() as session:
        print("Starting backfill...")
        today = datetime.date.today()
        
        # Get all distinct logins from user_updates (efficiently?)
        # For 3.5M rows, distinct on login might be slow but necessary.
        # Let's try to get latest update per user.
        # A recursive CTE or distinct on in postgres is good.
        # SQLAlchemy select(models.UserUpdate.login).distinct()
        
        print("Fetching users...")
        result = await session.execute(select(models.UserUpdate.login).distinct())
        logins = result.scalars().all()
        print(f"Found {len(logins)} users.")

        count = 0
        for login in logins:
            # Check if exists for today
            res = await session.execute(select(models.DailyUserStats).where(
                models.DailyUserStats.login == login,
                models.DailyUserStats.date == today
            ))
            if res.scalar_one_or_none():
                continue

            # Find start equity (yesterday's close)
            last_update_res = await session.execute(select(models.UserUpdate).where(
                models.UserUpdate.login == login,
                models.UserUpdate.received_at < datetime.datetime.combine(today, datetime.time.min)
            ).order_by(desc(models.UserUpdate.received_at)).limit(1))
            last_update = last_update_res.scalar_one_or_none()
            
            start_eq = last_update.equity if last_update else 0.0
            
            # If no previous history, maybe take the earliest of today? 
            # Or just leave 0. 
            # If we take today's earliest, P&L will be today's change. 
            if not last_update:
                # Try to find *any* update for today to set as base? 
                # No, if no yesterday, start equity is 0 (fresh account) or we assume 0.
                pass

            new_stat = models.DailyUserStats(
                login=login,
                date=today,
                equity_start=start_eq,
                deposit_daily=0.0,
                withdrawal_daily=0.0
            )
            session.add(new_stat)
            count += 1
            if count % 100 == 0:
                print(f"Processed {count} users...")
                await session.commit() # batch commit
        
        await session.commit()
        print(f"Backfill complete. Inserted {count} records.")

if __name__ == "__main__":
    import platform
    if platform.system() == 'Windows':
        asyncio.set_event_loop_policy(asyncio.WindowsSelectorEventLoopPolicy())
    asyncio.run(backfill_stats())
