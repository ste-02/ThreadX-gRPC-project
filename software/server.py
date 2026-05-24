import grpc
from concurrent import futures
import time
import struct
import queue
import serial
import threading

from sensor_reader_pb2_grpc import SensorReaderServicer as SensorReaderServicerInterface
from sensor_reader_pb2_grpc import add_SensorReaderServicer_to_server
from sensor_reader_pb2 import SensorData

CONST = 9.81 / 16384
START_BYTE = b'S'
FRAME_SIZE = 8 


def verify_checksum(x_raw: int, y_raw: int, z_raw: int, checksum: int) -> bool:
    # Checksum calcolato sui int16 little-endian, come fa il firmware
    return (x_raw + y_raw + z_raw) & 0xFF == checksum

def serial_get(channel):
    while channel.read(1) != START_BYTE:
        pass

    rest = channel.read(FRAME_SIZE - 1)
    packed = START_BYTE + rest

    # Little-endian per la checksum (come il firmware STM32)
    _, x_le, y_le, z_le, checksum = struct.unpack('<BhhhB', packed)

    if not verify_checksum(x_le, y_le, z_le, checksum):
        print(f"[WARN] Checksum mismatch: calcolato {(x_le + y_le + z_le) & 0xFF}, ricevuto {checksum}")
        return None

    # Big-endian per i valori reali (come li produce il MPU-6050)
    _, x, y, z, _ = struct.unpack('>BhhhB', packed)

    return x * CONST, y * CONST, z * CONST

Q = queue.Queue(100)

def serial_reader_thread():
    with serial.Serial(port='/dev/ttyACM1', baudrate=115200, timeout=1) as channel:
        while (True):
            if xyz := serial_get(channel):
                Q.put(xyz)


class SensorReaderServicer(SensorReaderServicerInterface):
    def Subscribe(self, request, context):
        print("Nuovo client gRPC connesso")
        context.add_callback(lambda: print("Client gRPC disconnesso"))
        while context.is_active():
            xyz =  Q.get()
            x, y, z = xyz
            obj = SensorData(x=x, y=y, z=z)
            yield obj
        

def serve():
    serial_reader = threading.Thread(target=serial_reader_thread)
    # Crea il server gRPC con un pool di thread
    server = grpc.server(futures.ThreadPoolExecutor(max_workers=10))
    
    # Registra il servizio nel server
    add_SensorReaderServicer_to_server(SensorReaderServicer(), server)
    
    # Ascolta sulla porta 50051
    server.add_insecure_port('[::]:50051')
    print("Server gRPC avviato sulla porta 50051...")

    serial_reader.start()
    server.start()
    
    # Mantieni il server attivo
    try:
        while True:
            time.sleep(86400)
    except KeyboardInterrupt:
        server.stop(0)

if __name__ == '__main__':
    serve()
