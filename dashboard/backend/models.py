from sqlalchemy import Column, Integer, String, Float, DateTime, BigInteger, Date, UniqueConstraint
from database import Base
import datetime

class Tick(Base):
    __tablename__ = "ticks"
    id = Column(Integer, primary_key=True, index=True)
    symbol = Column(String, index=True)
    bid = Column(Float)
    ask = Column(Float)
    volume = Column(Float)
    received_at = Column(DateTime, default=datetime.datetime.utcnow)

class UserUpdate(Base):
    __tablename__ = "user_updates"
    id = Column(Integer, primary_key=True, index=True)
    login = Column(BigInteger, index=True)
    equity = Column(Float)
    balance = Column(Float)
    margin_free = Column(Float)
    received_at = Column(DateTime, default=datetime.datetime.utcnow)

class Deal(Base):
    __tablename__ = "deals"
    ticket = Column(BigInteger, primary_key=True, index=True)
    login = Column(BigInteger, index=True)
    symbol = Column(String)
    action = Column(Integer)
    volume = Column(Float)
    price = Column(Float)
    entry_at = Column(DateTime, default=datetime.datetime.utcnow)

class Order(Base):
    __tablename__ = "orders"
    ticket = Column(BigInteger, primary_key=True, index=True)
    login = Column(BigInteger, index=True)
    symbol = Column(String)
    type = Column(Integer)
    volume = Column(Float)
    price = Column(Float)
    state = Column(Integer)
    updated_at = Column(DateTime, default=datetime.datetime.utcnow)

class MT5Group(Base):
    __tablename__ = "mt5_groups"
    path = Column(String, primary_key=True, index=True)
    tag = Column(String, nullable=True)

class MT5Symbol(Base):
    __tablename__ = "mt5_symbols"
    symbol = Column(String, primary_key=True, index=True)
    path = Column(String)
    digits = Column(Integer)

class DailyUserStats(Base):
    __tablename__ = "daily_user_stats"
    id = Column(Integer, primary_key=True, index=True)
    login = Column(BigInteger, index=True)
    date = Column(Date, index=True, default=datetime.date.today)
    equity_start = Column(Float, default=0.0)
    deposit_daily = Column(Float, default=0.0)
    withdrawal_daily = Column(Float, default=0.0)

    __table_args__ = (
        UniqueConstraint('login', 'date', name='unique_user_daily_stat'),
    )
