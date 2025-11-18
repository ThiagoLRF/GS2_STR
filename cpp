#include <WiFi.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "esp_task_wdt.h" 

// --- Definições do Projeto ---

// Lista de 5 redes seguras (requisito)
const char* safe_network_list[5] = {
    "FIAP_CORP_SECURE",
    "REDE_DIRETORIA_5G",
    "WIFI_RH_ISOLADO",
    "GUEST_FIAP_PORTAL",
    "LAB_ENGENHARIA_01"
};
const int safe_network_count = 5;


QueueHandle_t ssid_queue;
SemaphoreHandle_t safe_list_mutex;


#define LED_PIN 2 


void task_wifi_scanner(void *pvParameters) {
    char current_ssid[33]; 

    for (;;) {
        
        esp_task_wdt_reset();

        
        vTaskDelay(pdMS_TO_TICKS(5000)); 

        if (WiFi.status() == WL_CONNECTED) {
            
            strncpy(current_ssid, WiFi.SSID().c_str(), 32);
            current_ssid[32] = '\0'; 

            
            if (xQueueSend(ssid_queue, &current_ssid, pdMS_TO_TICKS(100)) != pdPASS) {
                
                Serial.println("[SCANNER] Erro: Fila de validacao cheia!");
            }
        } else {
             Serial.println("[SCANNER] WiFi desconectado. Aguardando...");
        }
    }
}


void task_network_validator(void *pvParameters) {
    char received_ssid[33];
    bool is_safe;

    for (;;) {
        
        if (xQueueReceive(ssid_queue, &received_ssid, portMAX_DELAY)) {
            
            
            esp_task_wdt_reset();
            
            is_safe = false; 

            
            if (xSemaphoreTake(safe_list_mutex, pdMS_TO_TICKS(1000))) {
                
                
                for (int i = 0; i < safe_network_count; i++) {
                    if (strcmp(received_ssid, safe_network_list[i]) == 0) {
                        is_safe = true;
                        break; 
                    }
                }
                
                
                xSemaphoreGive(safe_list_mutex);

            } else {
                Serial.println("[VALIDATOR] Erro: Nao conseguiu obter o semaforo!");
            }
            

            
            if (!is_safe) {
                
                Serial.printf("\n*** ALERTA DE SEGURANCA ***\n");
                Serial.printf("    Rede Nao Autorizada Detectada: %s\n", received_ssid);
                Serial.printf("    Disparando acoes de mitigacao...\n\n");
            } else {
                Serial.printf("[VALIDATOR] Rede OK: %s\n", received_ssid);
            }
        }
    }
}


void task_system_heartbeat(void *pvParameters) {
    pinMode(LED_PIN, OUTPUT);
    for (;;) {
        digitalWrite(LED_PIN, HIGH);
        vTaskDelay(pdMS_TO_TICKS(100));
        digitalWrite(LED_PIN, LOW);
        vTaskDelay(pdMS_TO_TICKS(1900));
        Serial.print("."); 
    }
}



void setup() {
    Serial.begin(115200);
    vTaskDelay(pdMS_TO_TICKS(1000)); 
    Serial.println("Iniciando Monitor de Rede Segura - GS 2025");

    
    WiFi.begin("Wokwi-GUEST", "");
    Serial.print("Conectando ao Wokwi-GUEST");
    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(500));
        Serial.print(".");
    }
    Serial.println("\nConectado!");
    Serial.print("SSID conectado: ");
    Serial.println(WiFi.SSID());
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    

    
    ssid_queue = xQueueCreate(5, sizeof(char[33]));

    
    safe_list_mutex = xSemaphoreCreateMutex();

    if (ssid_queue == NULL || safe_list_mutex == NULL) {
        Serial.println("ERRO CRITICO: Falha ao criar Fila ou Semaforo. Reiniciando...");
        ESP.restart();
    }

    
    xTaskCreatePinnedToCore(
        task_wifi_scanner,      
        "WiFi Scanner",         
        2048,                   
        NULL,                   
        2,                      
        NULL,                   
        0                       
    );

    xTaskCreatePinnedToCore(
        task_network_validator, 
        "Network Validator",    
        4096,                   
        NULL,                   
        3,                      
        NULL,                   
        0                       
    );

    xTaskCreatePinnedToCore(
        task_system_heartbeat,  
        "Heartbeat",            
        1024,                   
        NULL,                   
        1,                      
        NULL,                   
        1                       
    );

    
    
    esp_task_wdt_config_t wdt_config = {
        .timeout_ms = 15000,          
        .idle_core_mask = (1 << 0) | (1 << 1), 
        .trigger_panic = true         
    };
    
    

    
    esp_err_t wdt_init_result = esp_task_wdt_init(&wdt_config);

    if (wdt_init_result != ESP_OK) {
        Serial.println("ERRO CRITICO: Falha ao iniciar o WDT!");
    }

    
    TaskHandle_t scannerHandle = xTaskGetHandle("WiFi Scanner");
    TaskHandle_t validatorHandle = xTaskGetHandle("Network Validator");
    
    if (scannerHandle != NULL) {
        if (esp_task_wdt_add(scannerHandle) != ESP_OK) {
             Serial.println("Falha ao adicionar scanner ao WDT");
        }
    }
    
    if (validatorHandle != NULL) {
        if (esp_task_wdt_add(validatorHandle) != ESP_OK) {
            Serial.println("Falha ao adicionar validator ao WDT");
        }
    }

    Serial.println("Scheduler iniciado. Monitoramento ativo.");
}

void loop() {
    
    vTaskDelay(portMAX_DELAY);
}
