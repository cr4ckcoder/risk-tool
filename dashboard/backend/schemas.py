from pydantic import BaseModel
from datetime import datetime
from typing import Optional

class TickBase(BaseModel):
    symbol: str
    bid: float
    ask: float
    volume: float
    received_at: datetime
    class Config:
        from_attributes = True

class UserUpdateBase(BaseModel):
    login: int
    equity: float
    balance: float
    margin_free: float
    received_at: datetime
    
    # Computed/Enriched fields for Frontend P&L
    equity_prev_day: Optional[float] = 0.0
    deposit_today: Optional[float] = 0.0
    withdrawal_today: Optional[float] = 0.0
    class Config:
        from_attributes = True

class DealBase(BaseModel):
    ticket: int
    login: int
    symbol: str
    action: int
    volume: float
    price: float
    entry_at: datetime
    class Config:
        from_attributes = True

class OrderBase(BaseModel):
    ticket: int
    login: int
    symbol: str
    type: int
    volume: float
    price: float
    state: int
    updated_at: datetime
    class Config:
        from_attributes = True

class MT5GroupBase(BaseModel):
    path: str
    tag: Optional[str]
    class Config:
        from_attributes = True

class GroupTagUpdate(BaseModel):
    tag: str
