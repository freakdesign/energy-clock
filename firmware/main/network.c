// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Jason (Freakdesign)

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "network.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_random.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

/* Profiles may isolate credentials and polling; existing panel defaults stay unchanged. */
#ifndef PANEL_NET_NAMESPACE
#define PANEL_NET_NAMESPACE "panel_net"
#endif
#ifndef PANEL_SNAPSHOT_PATH
#define PANEL_SNAPSHOT_PATH "/v1/snapshot"
#endif
#ifndef PANEL_POLL_MS
#define PANEL_POLL_MS 5000
#endif
static const char *TAG="panel_network";
static volatile bool connected;
static QueueHandle_t outbox;
static char endpoint[128], ca[1400], bearer[96], boot[17];
static bool text(cJSON *root,const char *key,size_t min,size_t max) {
    cJSON *v=cJSON_GetObjectItemCaseSensitive(root,key);
    return cJSON_IsString(v)&&strlen(v->valuestring)>=min&&strlen(v->valuestring)<=max;
}
static bool valid(cJSON *r) {
    if(!text(r,"ssid",1,32)||!text(r,"password",8,63)||!text(r,"url",9,110)||!text(r,"token",64,64)||!text(r,"ca",100,1399))return false;
    const char *url=cJSON_GetObjectItemCaseSensitive(r,"url")->valuestring;
    if(strncmp(url,"https://",8)||strchr(url+8,'/')||strchr(url,'@')||strchr(url,'?')||strchr(url,'#'))return false;
    const char *token=cJSON_GetObjectItemCaseSensitive(r,"token")->valuestring;
    for(int i=0;i<64;i++)if(!((token[i]>='0'&&token[i]<='9')||(token[i]>='a'&&token[i]<='f')))return false;
    return strstr(cJSON_GetObjectItemCaseSensitive(r,"ca")->valuestring,"-----BEGIN CERTIFICATE-----")!=NULL;
}
bool panel_network_provision(cJSON *config) {
    if(!valid(config))return false;
    char *json=cJSON_PrintUnformatted(config);if(!json)return false;
    nvs_handle_t handle;esp_err_t result=nvs_open(PANEL_NET_NAMESPACE,NVS_READWRITE,&handle);
    if(result==ESP_OK){result=nvs_set_str(handle,"config",json);if(result==ESP_OK)result=nvs_commit(handle);nvs_close(handle);}
    free(json);return result==ESP_OK;
}
bool panel_network_connected(void){return connected;}
void panel_network_send(const char *json) {
    if(!outbox||!connected||strlen(json)>=512)return;
    char item[512]={0};strcpy(item,json);xQueueSend(outbox,item,0);
}
static void event_handler(void *arg,esp_event_base_t base,int32_t id,void *data) {
    (void)arg;(void)data;
    if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP)connected=true;
    if(base==WIFI_EVENT&&id==WIFI_EVENT_STA_DISCONNECTED)connected=false;
}
static bool request(const char *path,const char *body,char *response,size_t capacity) {
    char url[160];snprintf(url,sizeof(url),"%s%s",endpoint,path);
    esp_http_client_config_t config={.url=url,.cert_pem=ca,.timeout_ms=4000,.disable_auto_redirect=true,.buffer_size=2048};
    esp_http_client_handle_t client=esp_http_client_init(&config);if(!client)return false;
    esp_http_client_set_header(client,"Authorization",bearer);
    esp_http_client_set_header(client,"X-Panel-Boot",boot);
    if(body){esp_http_client_set_method(client,HTTP_METHOD_POST);esp_http_client_set_header(client,"Content-Type","application/json");}
    bool success=false;
    if(esp_http_client_open(client,body?strlen(body):0)!=ESP_OK)goto done;
    if(body&&esp_http_client_write(client,body,strlen(body))!=(int)strlen(body))goto done;
    int64_t length=esp_http_client_fetch_headers(client);
    if(esp_http_client_get_status_code(client)!=200||length<0||length>=(int64_t)capacity)goto done;
    int read=esp_http_client_read_response(client,response,capacity-1);
    if(read<0||(length>0&&read!=length))goto done;
    response[read]=0;success=true;
done:esp_http_client_close(client);esp_http_client_cleanup(client);return success;
}
static void worker(void *arg) {
    (void)arg;char item[512],response[2048];TickType_t next_poll=0,next_connect=0;
    while(1){
        TickType_t now=xTaskGetTickCount();
        if(!connected){
            if((int32_t)(now-next_connect)>=0){esp_wifi_connect();next_connect=now+pdMS_TO_TICKS(10000);}
            xQueueReset(outbox);vTaskDelay(pdMS_TO_TICKS(250));continue;
        }
        /* TLS certificate date validation must use a synchronized clock. */
        time_t clock_now;time(&clock_now);
        if(clock_now<1700000000){vTaskDelay(pdMS_TO_TICKS(250));continue;}
        if(xQueueReceive(outbox,item,0)==pdTRUE){
            bool ok=request("/v1/action",item,response,sizeof(response));
            ESP_LOGI(TAG,"Action transport %s; no retry",ok?"accepted":"failed");
        }
        if((int32_t)(now-next_poll)>=0){
            if(request(PANEL_SNAPSHOT_PATH,NULL,response,sizeof(response)))panel_ingest(response,true);
            next_poll=xTaskGetTickCount()+pdMS_TO_TICKS(PANEL_POLL_MS);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
void panel_network_start(void) {
    snprintf(boot,sizeof(boot),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
    esp_err_t result=nvs_flash_init();
    if(result!=ESP_OK){ESP_LOGE(TAG,"NVS unavailable; retained existing data, USB still available");return;}
    nvs_handle_t handle;if(nvs_open(PANEL_NET_NAMESPACE,NVS_READONLY,&handle)!=ESP_OK)return;
    size_t length=0;nvs_get_str(handle,"config",NULL,&length);
    if(length<2||length>2048){nvs_close(handle);return;}
    char *raw=malloc(length);if(!raw){nvs_close(handle);return;}
    result=nvs_get_str(handle,"config",raw,&length);nvs_close(handle);
    cJSON *config=result==ESP_OK?cJSON_Parse(raw):NULL;free(raw);
    if(!config||!valid(config)){cJSON_Delete(config);return;}
    wifi_config_t wifi={0};
    memcpy(wifi.sta.ssid,cJSON_GetObjectItemCaseSensitive(config,"ssid")->valuestring,strlen(cJSON_GetObjectItemCaseSensitive(config,"ssid")->valuestring));
    strcpy((char*)wifi.sta.password,cJSON_GetObjectItemCaseSensitive(config,"password")->valuestring);
    wifi.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    strcpy(endpoint,cJSON_GetObjectItemCaseSensitive(config,"url")->valuestring);
    strcpy(ca,cJSON_GetObjectItemCaseSensitive(config,"ca")->valuestring);
    snprintf(bearer,sizeof(bearer),"Bearer %s",cJSON_GetObjectItemCaseSensitive(config,"token")->valuestring);
    cJSON_Delete(config);
    ESP_ERROR_CHECK(esp_netif_init());ESP_ERROR_CHECK(esp_event_loop_create_default());esp_netif_create_default_wifi_sta();
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event_handler,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,event_handler,NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&wifi));
    outbox=xQueueCreate(1,512);
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_sntp_config_t time_config=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    ESP_ERROR_CHECK(esp_netif_sntp_init(&time_config));
    xTaskCreate(worker,"panel_https",8192,NULL,4,NULL);
    ESP_LOGI(TAG,"Wi-Fi configured; waiting for network and clock");
}
