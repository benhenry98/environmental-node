#include <Arduino.h>
#include <WiFi.h>

const char* ssid     = "652708";     
const char* password = "54195073"; 

WiFiServer server(80);

// Volatile storage slots for metrics parsed from incoming serial stream
String current_temp = "0.0";
String current_hum  = "0.0";
String current_gas  = "0";
String current_bmp  = "0";

// Simple parsing sequence to extract sub-strings between delimiters
String parse_packet_segment(String data, char prefix) {
    int start_idx = data.indexOf(prefix);
    if (start_idx == -1) return "0";
    start_idx = data.indexOf(':', start_idx) + 1;
    int end_idx = data.indexOf('|', start_idx);
    if (end_idx == -1) end_idx = data.indexOf('\r', start_idx);
    return data.substring(start_idx, end_idx);
}

void setup() {
    Serial.begin(115200); // Host USB logging
    
    // Hardware pipeline link to Mega TX2/RX2.
    // Explicitly overriding configuration to bind: Pin 16 = RX, Pin 17 = TX
    Serial2.begin(9600, SERIAL_8N1, 16, 17); 
    
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) { delay(500); }
    
    server.begin();
    Serial.print("Dashboard ready at: http://");
    Serial.println(WiFi.localIP());
}

void loop() {
    // 1. Read incoming bare-metal telemetry streams from the Mega
    if (Serial2.available()) {
        String raw_stream = Serial2.readStringUntil('\n');
        // Structural validation pass
        if (raw_stream.indexOf('T') != -1 && raw_stream.indexOf('G') != -1) {
            current_gas = parse_packet_segment(raw_stream, 'G');
            current_bmp = parse_packet_segment(raw_stream, 'B');
            
            String raw_t = parse_packet_segment(raw_stream, 'T');
            float t_val = raw_t.toFloat() / 10.0;
            current_temp = String(t_val, 1);
            
            String raw_h = parse_packet_segment(raw_stream, 'H');
            float h_val = raw_h.toFloat() / 10.0;
            current_hum = String(h_val, 1);
        }
    }

    // 2. Handle Browser Requests
    WiFiClient client = server.available();
    if (client) {
        String request = "";
        while (client.connected()) {
            if (client.available()) {
                char c = client.read();
                request += c;
                if (c == '\n') {
                    // Check if browser is pulling asynchronous JSON background background task data
                    if (request.indexOf("GET /json") >= 0) {
                        client.println("HTTP/1.1 200 OK");
                        client.println("Content-Type: application/json");
                        client.println("Connection: close");
                        client.println();
                        client.printf("{\"temp\":\"%s\",\"hum\":\"%s\",\"gas\":\"%s\",\"bmp\":\"%s\"}", 
                                      current_temp.c_str(), current_hum.c_str(), current_gas.c_str(), current_bmp.c_str());
                        break;
                    } 
                    // Serve complete HTML Dashboard Architecture layout framework
                    else if (request.indexOf("GET / ") >= 0 || request.indexOf("GET /index.html") >= 0) {
                        client.println("HTTP/1.1 200 OK");
                        client.println("Content-Type: text/html");
                        client.println("Connection: close");
                        client.println();
                        
                        client.println("<!DOCTYPE html><html><head>");
                        client.println("<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">");
                        client.println("<style>html{font-family:Arial;text-align:center;background:#f0f2f5;color:#333;}");
                        client.println(".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(200px,1fr));gap:20px;max-width:800px;margin:30px auto;padding:10px;}");
                        client.println(".card{background:white;padding:25px;border-radius:12px;box-shadow:0 4px 10px rgba(0,0,0,0.05);}");
                        client.println(".val{font-size:2.2rem;font-weight:bold;color:#007bff;margin-top:10px;}</style>");
                        
                        // Automated AJAX async background fetch script (Triggers every 5000ms)
                        client.println("<script>setInterval(function(){");
                        client.println("fetch('/json').then(response=>response.json()).then(data=>{");
                        client.println("document.getElementById('t').innerText=data.temp+' °C';");
                        client.println("document.getElementById('h').innerText=data.hum+' %';");
                        client.println("document.getElementById('g').innerText=data.gas+' ppm';");
                        client.println("document.getElementById('b').innerText=data.bmp+' Pa';");
                        client.println("});},5000);</script></head><body>");
                        
                        client.println("<h1>Environmental Node Dashboard</h1>");
                        client.println("<div class=\"grid\">");
                        client.printf("<div class=\"card\"><h3>MQ-6 Gas Index</h3><div id=\"g\" class=\"val\">%s ppm</div></div>", current_gas.c_str());
                        client.printf("<div class=\"card\"><h3>DHT22 Temperature</h3><div id=\"t\" class=\"val\">%s &deg;C</div></div>", current_temp.c_str());
                        client.printf("<div class=\"card\"><h3>DHT22 Humidity</h3><div id=\"h\" class=\"val\">%s %%</div></div>", current_hum.c_str());
                        client.printf("<div class=\"card\"><h3>BMP280 Pressure</h3><div id=\"b\" class=\"val\">%s Pa</div></div>", current_bmp.c_str());
                        client.println("</div></body></html>");
                        break;
                    }
                    request = "";
                }
            }
        }
        client.stop();
    }
}