from fastapi import FastAPI, WebSocket, WebSocketDisconnect, HTTPException
from pydantic import BaseModel
from send_to_esp import prepare, frame
import asyncio

app = FastAPI()
clients = set()
lock = asyncio.Lock()

class Message(BaseModel):
    text: str

@app.get("/status")
async def status():
    return {"connected": len(clients)}

@app.websocket("/ws")
async def socket(ws: WebSocket):
    await ws.accept()
    clients.add(ws)
    try:
        while True:
            print("ESP32:", await ws.receive_text(), flush=True)
    except WebSocketDisconnect:
        pass
    finally:
        clients.discard(ws)

@app.post("/message")
async def message(body: Message):
    try:
        lines = prepare(body.text)
    except ValueError as e:
        raise HTTPException(400, str(e))
    async with lock:
        if not clients:
            raise HTTPException(503, "ESP32 offline")
        sent = 0
        for ws in list(clients):
            try:
                await ws.send_text(frame(lines).decode("utf-8"))
                sent += 1
            except Exception:
                clients.discard(ws)
        if not sent:
            raise HTTPException(503, "ESP32 offline")
    return {"sent": sent, "lines": len(lines), "note": "Display ACK is logged in server console"}
