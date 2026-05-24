import grpc

# Importa i file generati
import sensor_reader_pb2
import sensor_reader_pb2_grpc

def run():
    # Apre un canale non sicuro (HTTP/2) verso il server
    with grpc.insecure_channel('localhost:50051') as channel:
        # Crea lo stub (il client)
        stub = sensor_reader_pb2_grpc.SensorReaderStub(channel)
        
        # Crea la richiesta
        request = sensor_reader_pb2.Empty()
        
        print("Invio richiesta al server...")
        # Esegue la chiamata
        for frame in stub.Subscribe(request):
            print(f"x={frame.x:+.4f}  y={frame.y:+.4f}  z={frame.z:+.4f}  m/s²")

        
if __name__ == '__main__':
    run()