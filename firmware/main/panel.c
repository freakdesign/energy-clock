// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Jason (Freakdesign)

#include "freertos/FreeRTOS.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <stdatomic.h>
#include "freertos/queue.h"
#include "driver/usb_serial_jtag.h"
#include "esp_system.h"
#include "network.h"
#include "panel_profile.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "lvgl.h"
#include "st7701_init.h"
#include "orientation.h"
#include "nvs.h"

LV_FONT_DECLARE(energy_clock_112);

#define WIDTH 480
#define HEIGHT 480
static i2c_master_dev_handle_t expander, imu;
static uint8_t *rotated_pixels;
static orientation_filter_t orientation={.candidate=-1};
static int orientation_zero=-1, orientation_direction=1;
static atomic_int orientation_request=ATOMIC_VAR_INIT(-1);
static atomic_int orientation_degrees, accel_x_mg, accel_y_mg, accel_z_mg;
static atomic_bool imu_healthy, orientation_calibrated;

static bool imu_write(uint8_t reg,uint8_t value) {
    uint8_t bytes[]={reg,value};
    return i2c_master_transmit(imu,bytes,2,50)==ESP_OK;
}
static void imu_init(i2c_master_bus_handle_t bus) {
    for(int address=0x6a;address<=0x6b;address++) {
        if(i2c_master_probe(bus,address,50)!=ESP_OK)continue;
        i2c_device_config_t config={.dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=address,.scl_speed_hz=400000};
        if(i2c_master_bus_add_device(bus,&config,&imu)!=ESP_OK)continue;
        uint8_t reg=0,id=0;
        if(i2c_master_transmit_receive(imu,&reg,1,&id,1,50)==ESP_OK&&id==0x05&&
           imu_write(0x08,0x00)&&imu_write(0x02,0x40)&&imu_write(0x03,0x18)&&
           imu_write(0x06,0x01)&&imu_write(0x08,0x01)) {
            ESP_LOGI("round","QMI8658 accelerometer ready; gyro disabled");return;
        }
        i2c_master_bus_rm_device(imu);imu=NULL;
    }
    ESP_LOGW("round","Orientation sensor unavailable; retaining fixed display");
}
static void orientation_load(void) {
    nvs_handle_t nvs;int8_t zero=-1,direction=1;
    if(nvs_open("panel_orient",NVS_READONLY,&nvs)==ESP_OK) {
        nvs_get_i8(nvs,"zero",&zero);nvs_get_i8(nvs,"direction",&direction);nvs_close(nvs);
    }
    if(zero>=0&&zero<=3&&(direction==1||direction==-1)) {
        orientation_zero=zero;orientation_direction=direction;atomic_store(&orientation_calibrated,true);
    }
}
static void orientation_poll(lv_display_t *display,uint32_t now) {
    static uint32_t previous;
    if((uint32_t)(now-previous)<100)return;
    previous=now;
    int request=atomic_exchange(&orientation_request,-1);
    if(request>=0) {
        int8_t zero=request&3,direction=(request&4)?-1:1;nvs_handle_t nvs;
        bool saved=false;
        if(nvs_open("panel_orient",NVS_READWRITE,&nvs)==ESP_OK) {
            saved=nvs_set_i8(nvs,"zero",zero)==ESP_OK&&nvs_set_i8(nvs,"direction",direction)==ESP_OK&&nvs_commit(nvs)==ESP_OK;
            nvs_close(nvs);
        }
        if(saved) {orientation_zero=zero;orientation_direction=direction;orientation.sampling=false;atomic_store(&orientation_calibrated,true);}
        printf("PANEL {\"type\":\"orient_saved\",\"ok\":%s}\n",saved?"true":"false");
    }
    uint8_t reg=0x35,raw[6];
    bool good=imu&&i2c_master_transmit_receive(imu,&reg,1,raw,6,50)==ESP_OK;
    atomic_store(&imu_healthy,good);
    if(!good) {orientation_update(&orientation,-1,now);return;}
    float x=(int16_t)((raw[1]<<8)|raw[0])/8192.0f;
    float y=(int16_t)((raw[3]<<8)|raw[2])/8192.0f;
    float z=(int16_t)((raw[5]<<8)|raw[4])/8192.0f;
    atomic_store(&accel_x_mg,(int)lroundf(x*1000));atomic_store(&accel_y_mg,(int)lroundf(y*1000));atomic_store(&accel_z_mg,(int)lroundf(z*1000));
    int quadrant=orientation_quadrant(x,y,z);
    int candidate=quadrant<0||orientation_zero<0?-1:(orientation_direction*(quadrant-orientation_zero)+4)%4;
    if(orientation_update(&orientation,candidate,now)) {
        lv_display_set_rotation(display,(lv_display_rotation_t)orientation.rotation);
        lv_obj_invalidate(lv_screen_active());
        atomic_store(&orientation_degrees,orientation.rotation*90);
        ESP_LOGI("round","ORIENTATION degrees=%d",orientation.rotation*90);
    }
}
static esp_lcd_panel_handle_t panel;
static lv_obj_t *value_label, *arc, *mode_label;
#if !PANEL_CLOCK_ENERGY
static lv_obj_t *detail_label;
#endif
static lv_obj_t *date_label;
#include "energy_face.h"
typedef struct { int percent, grid; float home, power, solar; bool live; bool network; } snapshot_t;
static snapshot_t shown={.percent=-1,.grid=-1,.home=NAN,.power=NAN,.solar=NAN};
static QueueHandle_t snapshots;
static portMUX_TYPE state_mux=portMUX_INITIALIZER_UNLOCKED;
static int64_t received_us;
static bool network_data;
static atomic_bool capture_requested;
static atomic_int preview_request;
static int preview_scene;
static int64_t preview_until;
static bool is_fresh(void) {
    portENTER_CRITICAL(&state_mux);
    int64_t received=received_us;
    portEXIT_CRITICAL(&state_mux);
    return received && esp_timer_get_time()-received<15000000;
}
static uint8_t output;

static uint8_t read_reg(uint8_t reg) {
    uint8_t value;
    ESP_ERROR_CHECK(i2c_master_transmit_receive(expander, &reg, 1, &value, 1, 1000));
    return value;
}
static void write_reg(uint8_t reg, uint8_t value) {
    uint8_t bytes[] = {reg, value};
    ESP_ERROR_CHECK(i2c_master_transmit(expander, bytes, sizeof bytes, 1000));
}
static void set_output(uint8_t mask, bool high) {
    output = high ? output | mask : output & ~mask;
    write_reg(1, output);
}
static void backlight(unsigned percent) {
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 8191 * percent / 100));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}
static void hardware_init(void) {
    ledc_timer_config_t timer = {.speed_mode=LEDC_LOW_SPEED_MODE, .duty_resolution=LEDC_TIMER_13_BIT,
        .timer_num=LEDC_TIMER_0, .freq_hz=4000, .clk_cfg=LEDC_AUTO_CLK};
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ledc_channel_config_t channel = {.gpio_num=6, .speed_mode=LEDC_LOW_SPEED_MODE,
        .channel=LEDC_CHANNEL_0, .timer_sel=LEDC_TIMER_0, .duty=0};
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
    i2c_master_bus_config_t bus_config = {.i2c_port=I2C_NUM_0, .sda_io_num=15, .scl_io_num=7,
        .clk_source=I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt=7, .flags.enable_internal_pullup=true};
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));
    i2c_device_config_t device = {.dev_addr_length=I2C_ADDR_BIT_LEN_7, .device_address=0x20, .scl_speed_hz=400000};
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device, &expander));
    imu_init(bus);
    // Set only LCD reset, LCD CS and buzzer outputs; preserve unrelated pins.
    output=read_reg(1);
    output=(output | 0x05) & ~0x80;
    write_reg(1, output);
    write_reg(3, read_reg(3) & ~0x85);
    set_output(1, false); vTaskDelay(pdMS_TO_TICKS(10));
    set_output(1, true); vTaskDelay(pdMS_TO_TICKS(10));
    spi_bus_config_t spi_bus = {.mosi_io_num=1, .miso_io_num=-1, .sclk_io_num=2,
        .quadwp_io_num=-1, .quadhd_io_num=-1};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &spi_bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t spi_config = {.command_bits=1, .address_bits=8,
        .clock_speed_hz=4000000, .mode=0, .spics_io_num=-1, .queue_size=1};
    spi_device_handle_t spi;
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &spi_config, &spi));
    // Keep CS high while configuring SCLK: setup edges must not enter the LCD command stream.
    set_output(4, false); vTaskDelay(pdMS_TO_TICKS(100));
    for (size_t i=0; i<sizeof(panel_init)/sizeof(panel_init[0]); i++) {
        if (panel_init[i].kind==2) {vTaskDelay(pdMS_TO_TICKS(panel_init[i].value)); continue;}
        spi_transaction_t t={.cmd=panel_init[i].kind, .addr=panel_init[i].value};
        ESP_ERROR_CHECK(spi_device_transmit(spi, &t));
    }
    esp_lcd_rgb_panel_config_t config = {
        .clk_src=LCD_CLK_SRC_DEFAULT, .data_width=16, .bits_per_pixel=16,
        .num_fbs=1, .bounce_buffer_size_px=WIDTH*10,
        .dma_burst_size=64, .pclk_gpio_num=41, .vsync_gpio_num=39,
        .hsync_gpio_num=38, .de_gpio_num=40, .disp_gpio_num=-1,
        .data_gpio_nums={5,45,48,47,21,14,13,12,11,10,9,46,3,8,18,17},
        .timings={.pclk_hz=18000000, .h_res=WIDTH, .v_res=HEIGHT,
            .hsync_back_porch=10, .hsync_front_porch=50, .hsync_pulse_width=8,
            .vsync_back_porch=18, .vsync_front_porch=8, .vsync_pulse_width=2,
            .flags.pclk_active_neg=false}, .flags.fb_in_psram=true};
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&config, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    set_output(4, true);
    ESP_ERROR_CHECK(spi_bus_remove_device(spi));
    ESP_ERROR_CHECK(spi_bus_free(SPI2_HOST));
}
static uint32_t tick_ms(void) { return (uint32_t)(esp_timer_get_time()/1000); }
static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    lv_area_t physical=*area;
    lv_display_rotation_t rotation=lv_display_get_rotation(display);
    if(rotation!=LV_DISPLAY_ROTATION_0) {
        int width=lv_area_get_width(area),height=lv_area_get_height(area);
        int stride=(rotation==LV_DISPLAY_ROTATION_180?width:height)*sizeof(uint16_t);
        assert((size_t)width*height<=WIDTH*40);
        lv_draw_rotate(pixels,rotated_pixels,width,height,width*sizeof(uint16_t),stride,rotation,LV_COLOR_FORMAT_RGB565);
        lv_display_rotate_area(display,&physical);pixels=rotated_pixels;
    }
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, physical.x1, physical.y1, physical.x2+1, physical.y2+1, pixels));
    lv_display_flush_ready(display);
}
static lv_obj_t *label(const char *text, const lv_font_t *font, int y, uint32_t color) {
    lv_obj_t *obj=lv_label_create(lv_screen_active());
    lv_label_set_text(obj,text);
    lv_obj_set_style_text_font(obj,font,0);
    lv_obj_set_style_text_color(obj,lv_color_hex(color),0);
    lv_obj_align(obj,LV_ALIGN_CENTER,0,y);
    return obj;
}
static bool string(cJSON *v,size_t max) {
    if(!cJSON_IsString(v)||!v->valuestring||strlen(v->valuestring)>max)return false;
    for(const unsigned char *p=(void*)v->valuestring;*p;p++)if(*p<32||*p>126)return false;
    return true;
}
static bool power_value(cJSON *value, bool positive, float *out) {
    if(!string(value,16))return false;
    const char *v=value->valuestring;
    if(!strcmp(v,"--")){*out=NAN;return true;}
    const char *p=v;if(*p=='-')p++;
    if(*p<'0'||*p>'9')return false;
    while(*p>='0'&&*p<='9')p++;
    if(*p=='.'){p++;if(*p<'0'||*p>'9')return false;while(*p>='0'&&*p<='9')p++;}
    if(strcmp(p,"kW"))return false;
    float n=strtof(v,NULL);
    if(!isfinite(n)||fabsf(n)>99.9f||(positive&&n<0))return false;
    *out=n;return true;
}
void panel_ingest(const char *line,bool network) {
    cJSON *root=cJSON_Parse(line);if(!root)return;
    cJSON *type=cJSON_GetObjectItemCaseSensitive(root,"type");
    if(!string(type,16))goto done;
    if(!network&&!strcmp(type->valuestring,"preview")) {
        cJSON *scene=cJSON_GetObjectItemCaseSensitive(root,"scene");
        if(string(scene,12)) {
            int request=!strcmp(scene->valuestring,"live")?1:!strcmp(scene->valuestring,"day")?2:!strcmp(scene->valuestring,"night")?3:!strcmp(scene->valuestring,"unknown")?4:!strcmp(scene->valuestring,"offline")?5:0;
            if(request)atomic_store(&preview_request,request);
        }
        goto done;
    }
    if(!network&&!strcmp(type->valuestring,"capture")){atomic_store(&capture_requested,true);goto done;}
    if(!network&&!strcmp(type->valuestring,"provision")) {
        bool saved=panel_network_provision(cJSON_GetObjectItemCaseSensitive(root,"config"));
        printf("PANEL {\"type\":\"provisioned\",\"ok\":%s}\n",saved?"true":"false");
        if(saved){fflush(stdout);vTaskDelay(pdMS_TO_TICKS(500));esp_restart();}
        goto done;
    }
    if(!network&&!strcmp(type->valuestring,"orient_config")) {
        cJSON *zero=cJSON_GetObjectItemCaseSensitive(root,"zero"),*direction=cJSON_GetObjectItemCaseSensitive(root,"direction");
        if(cJSON_IsNumber(zero)&&zero->valuedouble==zero->valueint&&zero->valueint>=0&&zero->valueint<=3&&
           cJSON_IsNumber(direction)&&(direction->valuedouble==1||direction->valuedouble==-1))
            atomic_store(&orientation_request,zero->valueint|(direction->valueint<0?4:0));
        goto done;
    }
    if(!network&&!strcmp(type->valuestring,"orient_status")) {
        printf("PANEL {\"type\":\"orientation\",\"sensor\":%s,\"calibrated\":%s,\"degrees\":%d,\"x_mg\":%d,\"y_mg\":%d,\"z_mg\":%d}\n",
          atomic_load(&imu_healthy)?"true":"false",atomic_load(&orientation_calibrated)?"true":"false",atomic_load(&orientation_degrees),
          atomic_load(&accel_x_mg),atomic_load(&accel_y_mg),atomic_load(&accel_z_mg));goto done;
    }
    if(!network&&!strcmp(type->valuestring,"status")) {
        portENTER_CRITICAL(&state_mux);bool net=network_data;portEXIT_CRITICAL(&state_mux);
        printf("PANEL {\"type\":\"status\",\"device\":\"%s\",\"fresh\":%s,\"wifi\":%s,\"network_data\":%s,\"layout\":\"%s\"}\n",PANEL_DEVICE,is_fresh()?"true":"false",panel_network_connected()?"true":"false",net?"true":"false",PANEL_CLOCK_ENERGY?"clock-energy":"gauge");
        goto done;
    }
    cJSON *dev=cJSON_GetObjectItemCaseSensitive(root,"device"),*hash=cJSON_GetObjectItemCaseSensitive(root,"profile");
    cJSON *mode=cJSON_GetObjectItemCaseSensitive(root,"mode"),*nonce=cJSON_GetObjectItemCaseSensitive(root,"nonce");
    cJSON *values=cJSON_GetObjectItemCaseSensitive(root,"values"),*actions=cJSON_GetObjectItemCaseSensitive(root,"actions");
    if(strcmp(type->valuestring,"snapshot")||!string(dev,32)||strcmp(dev->valuestring,PANEL_DEVICE)||!string(hash,64)||strcmp(hash->valuestring,PANEL_PROFILE_HASH)||!string(mode,7)||(strcmp(mode->valuestring,"LIVE")&&strcmp(mode->valuestring,"DEMO"))||!string(nonce,32)||strlen(nonce->valuestring)!=32||!cJSON_IsObject(values)||!cJSON_IsArray(actions)||cJSON_GetArraySize(actions)!=0)goto done;
    cJSON *value=cJSON_GetObjectItemCaseSensitive(values,PANEL_SOURCE);
    if(!string(value,8))goto done;
    int percent=-1;
    if(strcmp(value->valuestring,"--")) {
        const char *v=value->valuestring;
        if(*v<'0'||*v>'9')goto done;
        char *end;double parsed=strtod(v,&end);
        if(!isfinite(parsed)||parsed<0||parsed>100||strcmp(end,"%"))goto done;
        percent=(int)lround(parsed);
    }
    snapshot_t snapshot={.percent=percent,.grid=-1,.home=NAN,.power=NAN,.solar=NAN,.live=!strcmp(mode->valuestring,"LIVE"),.network=network};
#if PANEL_CLOCK_ENERGY
    if(!power_value(cJSON_GetObjectItemCaseSensitive(values,PANEL_HOME_SOURCE),true,&snapshot.home)||!power_value(cJSON_GetObjectItemCaseSensitive(values,PANEL_POWER_SOURCE),false,&snapshot.power))goto done;
    cJSON *solar=cJSON_GetObjectItemCaseSensitive(values,"energy.solar");
    if(solar&&!power_value(solar,true,&snapshot.solar))snapshot.solar=NAN;
    cJSON *grid=cJSON_GetObjectItemCaseSensitive(values,PANEL_GRID_SOURCE);
    if(!string(grid,3))goto done;
    if(!strcmp(grid->valuestring,"on"))snapshot.grid=1;
    else if(!strcmp(grid->valuestring,"off"))snapshot.grid=0;
    else if(strcmp(grid->valuestring,"--"))goto done;
#endif
    xQueueOverwrite(snapshots,&snapshot);
done:cJSON_Delete(root);
}
static void center_text(lv_obj_t *obj,const char *text,int y) {
    lv_label_set_text(obj,text);lv_obj_align(obj,LV_ALIGN_CENTER,0,y);
}
static void render_snapshot(bool fresh) {
    snapshot_t actual=shown;
    bool saved_night=solar_night;
    int saved_candidate=solar_candidate;
    int64_t saved_candidate_us=solar_candidate_us;
    bool preview=preview_scene&&esp_timer_get_time()<preview_until;
    if(preview) {
        shown=(snapshot_t){.percent=72,.grid=1,.home=.9f,.power=-1.2f,.solar=3.2f,.live=false};
        fresh=preview_scene!=4;
        if(preview_scene==2){shown.solar=0;shown.home=1.9f;shown.power=1.9f;}
        if(preview_scene==3)shown.solar=NAN;
        solar_night=preview_scene==2;
    }
    uint32_t colour=!fresh||shown.grid<0?0x8b9aa8:shown.grid?0x55efad:0xffbc39;
#if PANEL_CLOCK_ENERGY
    lv_obj_set_style_arc_color(arc,lv_color_hex(colour),LV_PART_INDICATOR);
    lv_obj_set_style_text_color(mode_label,lv_color_hex(colour),0);

    const char *status=!fresh?"OFFLINE":shown.grid<0?"GRID UNKNOWN":shown.grid?"GRID ON":"GRID OFF";
    char demo_status[32];
    if(preview||(fresh&&!shown.live)){snprintf(demo_status,sizeof demo_status,"DEMO %s",status);status=demo_status;}
    center_text(mode_label,status,-82);
    solar_face_render(fresh,shown.percent,shown.power,shown.home,shown.solar);
#else
    if(fresh&&shown.percent>=0)lv_label_set_text_fmt(value_label,"%d%%",shown.percent);else lv_label_set_text(value_label,"--");
    center_text(mode_label,!fresh?"OFFLINE":shown.live?"LIVE":"DEMO",84);
    center_text(detail_label,!fresh?"No data":shown.percent<0?"Unavailable":shown.live?"Battery charge":"Sample data",130);
#endif
    lv_arc_set_value(arc,fresh&&shown.percent>=0?shown.percent:0);
    shown=actual;
    if(preview){solar_night=saved_night;solar_candidate=saved_candidate;solar_candidate_us=saved_candidate_us;}
}
static void render_clock(void) {
#if PANEL_CLOCK_ENERGY
    time_t now=time(NULL);struct tm local;
    char clock[12]="--:--",date[32]="TIME SYNC";
    if(now>1700000000&&localtime_r(&now,&local)) {
        strftime(clock,sizeof clock,"%H:%M",&local);
        static const char *days[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
        static const char *months[]={"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
        snprintf(date,sizeof date,"%s %02d %s",days[local.tm_wday],local.tm_mday,months[local.tm_mon]);
    }
    if(strcmp(lv_label_get_text(value_label),clock))center_text(value_label,clock,-5);
    if(strcmp(lv_label_get_text(date_label),date))center_text(date_label,date,-125);
#endif
}
static void capture_frame(lv_display_t *display) {
    lv_refr_now(display);
    void *framebuffer=NULL;
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(panel,1,&framebuffer));
    uint16_t *fb=framebuffer;
    static const char hex[]="0123456789abcdef";
    char row[WIDTH*4+40];
    for(int y=0;y<HEIGHT;y++) {
        int n=snprintf(row,sizeof row,"FRAME_ROW %03d ",y);
        for(int x=0;x<WIDTH;x++) {
            uint16_t pixel=fb[y*WIDTH+x];
            for(int shift=12;shift>=0;shift-=4)row[n++]=hex[(pixel>>shift)&15];
        }
        row[n++]='\n';
        for(int sent=0;sent<n;) {
            int written=usb_serial_jtag_write_bytes(row+sent,n-sent,pdMS_TO_TICKS(100));
            if(written<=0)return;
            sent+=written;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
static void serial_task(void *arg) {
    (void)arg;char line[2048];size_t used=0;bool overflow=false;unsigned char byte;
    for(;;) {
        if(usb_serial_jtag_read_bytes(&byte,1,pdMS_TO_TICKS(100))<=0)continue;
        if(byte=='\n'){if(!overflow){line[used]=0;panel_ingest(line,false);}used=0;overflow=false;}
        else if(byte!='\r'){if(used<sizeof(line)-1)line[used++]=byte;else overflow=true;}
    }
}
void app_main(void) {
    ESP_LOGI("round", "Starting display-only network panel; no household actions");
    hardware_init();
    lv_init(); lv_tick_set_cb(tick_ms);
    lv_display_t *display=lv_display_create(WIDTH,HEIGHT);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);
    const size_t bytes=WIDTH*40*sizeof(uint16_t);
    void *buffer=heap_caps_malloc(bytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    assert(buffer);
    rotated_pixels=heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    assert(rotated_pixels);
    lv_display_set_buffers(display,buffer,NULL,bytes,LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display,flush);
    lv_obj_set_style_bg_color(lv_screen_active(),lv_color_hex(0x09131c),0);
    lv_obj_set_scrollable(lv_screen_active(),false);
    arc=lv_arc_create(lv_screen_active());
    lv_obj_set_size(arc,PANEL_CLOCK_ENERGY?456:424,PANEL_CLOCK_ENERGY?456:424); lv_obj_center(arc);
    lv_arc_set_rotation(arc,PANEL_CLOCK_ENERGY?270:135); lv_arc_set_bg_angles(arc,0,PANEL_CLOCK_ENERGY?360:270); lv_arc_set_range(arc,0,100);
    lv_obj_remove_style(arc,NULL,LV_PART_KNOB);
    lv_obj_set_clickable(arc,false);
    lv_obj_set_style_arc_width(arc,16,LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc,16,LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc,lv_color_hex(0x243441),LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc,lv_color_hex(0x47dbb1),LV_PART_INDICATOR);
#if PANEL_CLOCK_ENERGY
    /* UTC is the portable default. Set TZ to a POSIX timezone rule for local time. */
    setenv("TZ","UTC0",1);tzset();
    date_label=label("TIME SYNC",&lv_font_montserrat_28,-125,0xbdd0da);
    mode_label=label("OFFLINE",&lv_font_montserrat_24,-82,0x8b9aa8);
    value_label=label("--:--",&energy_clock_112,-5,0xffffff);
    solar_face_init();
    solar_face_render(false,-1,NAN,NAN,NAN);
#else
    label(PANEL_TITLE,&lv_font_montserrat_32,-96,0xbdd0da);
    value_label=label("--",&lv_font_montserrat_48,-16,0xffffff);
    lv_obj_set_style_transform_scale(value_label,384,0);
    mode_label=label("OFFLINE",&lv_font_montserrat_32,84,0xffcf70);
    detail_label=label("No data",&lv_font_montserrat_32,130,0xbdd0da);
#endif
    lv_arc_set_value(arc,0); lv_refr_now(display);
    vTaskDelay(pdMS_TO_TICKS(100)); backlight(45);
    ESP_LOGI("round", "DISPLAY_READY backlight_duty=%lu expander_out=0x%02x config=0x%02x",
        (unsigned long)ledc_get_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0), read_reg(1), read_reg(3));
    snapshots=xQueueCreate(1,sizeof(snapshot_t)); assert(snapshots);
    usb_serial_jtag_driver_config_t usb={.tx_buffer_size=2048,.rx_buffer_size=2048};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    panel_network_start();
    orientation_load();
    xTaskCreate(serial_task,"panel_serial",6144,NULL,5,NULL);
    printf("PANEL {\"type\":\"ready\",\"device\":\"%s\",\"profile\":\"%s\"}\n",PANEL_DEVICE,PANEL_PROFILE_HASH);
    ESP_LOGI("round", "PILOT_READY 480x480 RGB565; input=none");
    uint32_t last=tick_ms(); bool was_fresh=false;
    for (;;) {
        snapshot_t next;
        if (xQueueReceive(snapshots,&next,0)==pdTRUE) {
            portENTER_CRITICAL(&state_mux);
            received_us=esp_timer_get_time();network_data=next.network;
            portEXIT_CRITICAL(&state_mux);
            shown=next;render_snapshot(true);
            was_fresh=true;
            printf("PANEL {\"type\":\"snapshot_applied\",\"device\":\"%s\"}\n",PANEL_DEVICE);
        }
        if(was_fresh&&!is_fresh()) {
            was_fresh=false;
            render_snapshot(false);
        }
        int preview=atomic_exchange(&preview_request,0);
        if(preview){
            preview_scene=preview-1;preview_until=esp_timer_get_time()+60000000;render_snapshot(is_fresh());
            printf("PANEL {\"type\":\"preview_applied\",\"scene\":%d}\n",preview_scene);
        }
        if(preview_scene&&esp_timer_get_time()>=preview_until){preview_scene=0;render_snapshot(is_fresh());}
        orientation_poll(display,tick_ms());
        render_clock();
        lv_timer_handler();
        if(atomic_exchange(&capture_requested,false))capture_frame(display);
        if ((uint32_t)(tick_ms()-last)>=5000) {
            last=tick_ms();
            ESP_LOGI("round", "PANEL_TICK fresh=%d wifi=%d free_internal=%u stack_free=%u",is_fresh(),panel_network_connected(),(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),(unsigned)uxTaskGetStackHighWaterMark(NULL));
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
