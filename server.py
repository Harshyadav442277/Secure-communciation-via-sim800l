from flask import Flask, request

app = Flask(__name__)

@app.route('/data', methods=['GET'])
def receive_data():
    # Grab the data sent in the URL by the ESP32
    message = request.args.get('message', 'No message sent')
    
    print("\n--- NEW DATA RECEIVED ---")
    print(f"Data from ESP32: {message}")
    print("-------------------------\n")
    
    return "Data received successfully by the laptop!", 200

if __name__ == '__main__':
    # Runs the server locally on port 5000
    app.run(host='0.0.0.0', port=5000)