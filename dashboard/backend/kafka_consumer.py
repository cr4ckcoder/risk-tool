import asyncio
import json
from aiokafka import AIOKafkaConsumer
from settings import settings

class KafkaManager:
    def __init__(self):
        self.consumer = AIOKafkaConsumer(
            "user", "tick", "position",
            bootstrap_servers=settings.KAFKA_BOOTSTRAP_SERVERS,
            group_id="dashboard_backend",
            auto_offset_reset="latest" # We want real-time updates
        )
        self.running = False

    async def start(self):
        await self.consumer.start()
        self.running = True
        print("Kafka Consumer started")

    async def stop(self):
        self.running = False
        await self.consumer.stop()
        print("Kafka Consumer stopped")

    async def consume(self):
        try:
            async for msg in self.consumer:
                if not self.running: break
                yield msg.topic, json.loads(msg.value.decode('utf-8'))
        except Exception as e:
            print(f"Error consuming kafka: {e}")
