#include <avr/io.h>
#include <util/delay.h>
#include <stdio.h>

// --- Peripheral Definitions ---
#define DHT_PORT PORTA
#define DHT_DDR  DDRA
#define DHT_PIN  PINA
#define DHT_BIT  PA0

#define BUZZER_DDR  DDRB
#define BUZZER_PORT PORTB
#define BUZZER_BIT  PB4

// Explicit documentation for your analog gas channel
#define GAS_ADC_CHANNEL 0 // Channel 0 maps directly to physical pin A0

// --- LCD 1602 Control Pins (PORTB) ---
#define LCD_CTRL_PORT PORTB
#define LCD_CTRL_DDR  DDRB
#define LCD_RS        PB6
#define LCD_EN        PB5

// --- LCD 1602 Data Pins (Mixed High-Speed Ports) ---
void lcd_data_pins_init() {
    DDRE |= (1 << DDE3) | (1 << DDE5) | (1 << DDE4); // Pins 5, 3, 2
    DDRG |= (1 << DDG5);                             // Pin 4
}

void lcd_write_4bit(uint8_t nibble) {
    if (nibble & 0x01) PORTE |= (1 << PORTE3); else PORTE &= ~(1 << PORTE3); // D4 -> Pin 5
    if (nibble & 0x02) PORTG |= (1 << PORTG5); else PORTG &= ~(1 << PORTG5); // D5 -> Pin 4
    if (nibble & 0x04) PORTE |= (1 << PORTE5); else PORTE &= ~(1 << PORTE5); // D6 -> Pin 3
    if (nibble & 0x08) PORTE |= (1 << PORTE4); else PORTE &= ~(1 << PORTE4); // D7 -> Pin 2
}

// --- Bare-Metal Serial Config ---
#define BAUD 9600
#define MYUBRR ((F_CPU / (BAUD * 16UL)) - 1)

void usart0_init(unsigned int ubrr) {
    UBRR0H = (unsigned char)(ubrr >> 8); UBRR0L = (unsigned char)ubrr;
    UCSR0B = (1 << TXEN0); UCSR0C = (1 << UCSZ01) | (1 << UCSZ00); 
}
void usart0_print(const char* str) { while (*str) { while (!(UCSR0A & (1 << UDRE0))); UDR0 = *str++; } }

void usart1_init(unsigned int ubrr) {
    UBRR1H = (unsigned char)(ubrr >> 8); UBRR1L = (unsigned char)ubrr;
    UCSR1B = (1 << TXEN1); UCSR1C = (1 << UCSZ11) | (1 << UCSZ10); 
}
void usart1_print(const char* str) { while (*str) { while (!(UCSR1A & (1 << UDRE1))); UDR1 = *str++; } }

// --- USART2 Engine (Added for ESP32 Physical Interface on Pins 16/17) ---
void usart2_init(unsigned int ubrr) {
    UBRR2H = (unsigned char)(ubrr >> 8); UBRR2L = (unsigned char)ubrr;
    UCSR2B = (1 << TXEN2);                  // Enable Transmitter 2
    UCSR2C = (1 << UCSZ21) | (1 << UCSZ20); // 8-bit characters frame
}
void usart2_print(const char* str) { while (*str) { while (!(UCSR2A & (1 << UDRE2))); UDR2 = *str++; } }

// --- LCD Parallel Driver Engine ---
void lcd_cmd(uint8_t cmd) {
    LCD_CTRL_PORT &= ~(1 << LCD_RS); // RS low for command
    
    // Send high nibble
    lcd_write_4bit(cmd >> 4);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN);
    _delay_us(200);
    
    // Send low nibble
    lcd_write_4bit(cmd & 0x0F);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN);
    _delay_ms(2);
}

void lcd_char(char data) {
    LCD_CTRL_PORT |= (1 << LCD_RS); // RS high for character text data
    
    // Send high nibble
    lcd_write_4bit(data >> 4);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN);
    _delay_us(200);
    
    // Send low nibble
    lcd_write_4bit(data & 0x0F);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN);
    _delay_us(100);
}

void lcd_init() {
    _delay_ms(100); // Wait for LCD internal power rail to fully stabilize
    
    lcd_data_pins_init();
    LCD_CTRL_DDR |= (1 << LCD_RS) | (1 << LCD_EN);
    
    LCD_CTRL_PORT &= ~(1 << LCD_RS); // Clear RS pin (Instruction mode)

    // --- Hard-Coded 4-Bit Hardware Handshake Sequence ---
    lcd_write_4bit(0x03);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN); _delay_ms(5);
    
    lcd_write_4bit(0x03);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN); _delay_us(200);
    
    lcd_write_4bit(0x03);
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN); _delay_us(200);

    // Step 2: Formally shift it into 4-bit bus mode
    lcd_write_4bit(0x02); 
    LCD_CTRL_PORT |= (1 << LCD_EN); _delay_us(1); LCD_CTRL_PORT &= ~(1 << LCD_EN); _delay_ms(2);

    lcd_cmd(0x28); // 4-bit mode, 2 rows, 5x8 matrix font layout
    lcd_cmd(0x0C); // Display ON, Cursor OFF
    lcd_cmd(0x06); // Entry Mode: Auto-increment rightwards
    lcd_cmd(0x01); // Flash Wipe RAM memory clear
    _delay_ms(2);
}

void lcd_print(const char* str) { while (*str) lcd_char(*str++); }

// --- Sensor Drivers (I2C, ADC, DHT) ---
#define BMP280_ADDRESS 0x76  
void i2c_init() { TWBR = 72; TWSR = 0x00; }
void i2c_start() { TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN); while (!(TWCR & (1 << TWINT))); }
void i2c_stop() { TWCR = (1 << TWINT) | (1 << TWSTO) | (1 << TWEN); while (TWCR & (1 << TWSTO)); }
void i2c_write(uint8_t d) { TWDR = d; TWCR = (1 << TWINT) | (1 << TWEN); while (!(TWCR & (1 << TWINT))); }
uint8_t i2c_read(uint8_t ack) { TWCR = (1 << TWINT) | (1 << TWEN) | (ack ? (1 << TWEA) : 0); while (!(TWCR & (1 << TWINT))); return TWDR; }

int32_t bmp_read() {
    i2c_start(); i2c_write(BMP280_ADDRESS << 1); i2c_write(0xF4); i2c_write(0x21); i2c_stop();
    _delay_ms(10);
    i2c_start(); i2c_write(BMP280_ADDRESS << 1); i2c_write(0xFA);
    i2c_start(); i2c_write((BMP280_ADDRESS << 1) | 1);
    uint8_t m = i2c_read(1); uint8_t l = i2c_read(1); uint8_t x = i2c_read(0); i2c_stop();
    return ((int32_t)m << 12) | ((int32_t)l << 4) | ((int32_t)x >> 4);
}

void adc_init() { ADMUX = (1 << REFS0); ADCSRA = (1 << ADEN) | 0x07; }
uint16_t adc_read() {
    ADMUX = (ADMUX & 0xE0) | GAS_ADC_CHANNEL; 
    ADCSRA |= (1 << ADSC);
    uint16_t t = 0xFFFF; while ((ADCSRA & (1 << ADSC)) && t > 0) t--;
    return ADC;
}

int8_t read_dht(uint8_t *data) {
    DHT_DDR |= (1 << DHT_BIT); DHT_PORT &= ~(1 << DHT_BIT); _delay_ms(20);
    DHT_PORT |= (1 << DHT_BIT); _delay_us(30); DHT_DDR &= ~(1 << DHT_BIT);
    uint16_t c = 0;
    while (DHT_PIN & (1 << DHT_BIT)) { if (++c > 1000) return -1; } _delay_us(80);
    c = 0; while (!(DHT_PIN & (1 << DHT_BIT))) { if (++c > 1000) return -2; } _delay_us(80);
    for (uint8_t j = 0; j < 5; j++) {
        for (uint8_t i = 0; i < 8; i++) {
            c = 0; while (!(DHT_PIN & (1 << DHT_BIT))) { if (++c > 2000) return -4; } _delay_us(40);
            if (DHT_PIN & (1 << DHT_BIT)) {
                data[j] |= (1 << (7 - i));
                c = 0; while (DHT_PIN & (1 << DHT_BIT)) { if (++c > 2000) return -5; }
            }
        }
    }
    return ((uint8_t)(data[0] + data[1] + data[2] + data[3]) == data[4]) ? 0 : -3;
}

// --- Executive Logic Execution ---
int main(void) {
    usart0_init(MYUBRR); 
    usart1_init(MYUBRR); 
    usart2_init(MYUBRR); // Fire up USART2 linked to Mega physical Pins 16 & 17
    lcd_init(); 
    adc_init(); 
    i2c_init();
    
    BUZZER_DDR |= (1 << BUZZER_BIT);
    
    char out_buf[64]; char line1[17]; char line2[17];

    while (1) {
        uint8_t dht_data[5] = {0};
        uint16_t gas = adc_read();
        int32_t raw_bmp = bmp_read();
        
        read_dht(dht_data);

        uint16_t hum = (dht_data[0] << 8) | dht_data[1];
        uint16_t temp = (dht_data[2] << 8) | dht_data[3];

        sprintf(out_buf, "T:%u|H:%u|G:%u|B:%ld\r\n", temp, hum, gas, raw_bmp);
        usart0_print(out_buf); // Prints via USB
        usart1_print(out_buf); // Prints via HM-10 BLE
        usart2_print(out_buf); // Prints via physical Voltage Divider to ESP32 RX2

        // Clear display before updating values
        lcd_cmd(0x01); 
        
        // Print Row 1
        sprintf(line1, "Gas:%u T:%u.%u", gas, temp/10, temp%10);
        lcd_cmd(0x80); 
        lcd_print(line1);
        
        // Print Row 2
        if (gas > 450) { 
            lcd_cmd(0xC0); 
            lcd_print("[CRITICAL WARNING]");
            
            // Integrated passive/active defensive alert routine
            BUZZER_PORT |= (1 << BUZZER_BIT);  
            _delay_ms(200);
            BUZZER_PORT &= ~(1 << BUZZER_BIT);

            for (int i = 0; i < 200; i++) {
                BUZZER_PORT |= (1 << BUZZER_BIT);  
                _delay_us(500);
                BUZZER_PORT &= ~(1 << BUZZER_BIT); 
                _delay_us(500);
            }
        } else {
            sprintf(line2, "Hum:%u.%u%% B:%ld", hum/10, hum%10, raw_bmp / 10000);
            lcd_cmd(0xC0); 
            lcd_print(line2);
        }

        _delay_ms(1500);
    }
}