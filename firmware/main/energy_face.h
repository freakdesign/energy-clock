// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Jason (Freakdesign)

/* Small, code-drawn icons and fixed-size rows; no image/font runtime dependency. */
static lv_obj_t *solar_arc, *battery_row, *battery_text, *flow_row;
static lv_obj_t *home_number, *home_unit, *house_icon, *solar_icon, *solar_number, *solar_unit, *flow_divider, *moon_icon;
static int flow_width;
static bool solar_night;
static int64_t solar_candidate_us;
static int solar_candidate=-1;
/* User-selected useful-output target, not inverter capacity; the arc saturates above it. */
#ifndef PANEL_SOLAR_MAX_KW
#define PANEL_SOLAR_MAX_KW 7.0f
#endif
static lv_obj_t *plain(lv_obj_t *parent,int w,int h) {
    lv_obj_t *o=lv_obj_create(parent);lv_obj_remove_style_all(o);lv_obj_set_size(o,w,h);
    lv_obj_set_scrollable(o,false);lv_obj_set_clickable(o,false);return o;
}
static lv_obj_t *stroke(lv_obj_t *parent,const lv_point_precise_t *p,int n,uint32_t colour) {
    lv_obj_t *o=lv_line_create(parent);lv_line_set_points(o,p,n);
    lv_obj_set_style_line_color(o,lv_color_hex(colour),0);lv_obj_set_style_line_width(o,2,0);
    lv_obj_set_style_line_rounded(o,true,0);return o;
}
static lv_obj_t *ring_shape(lv_obj_t *parent,int x,int y,int w,int h,uint32_t colour,int radius) {
    lv_obj_t *o=plain(parent,w,h);lv_obj_set_pos(o,x,y);lv_obj_set_style_border_width(o,2,0);
    lv_obj_set_style_border_color(o,lv_color_hex(colour),0);lv_obj_set_style_radius(o,radius,0);return o;
}
static lv_obj_t *face_icon(lv_obj_t *parent,int kind,uint32_t colour) {
    lv_obj_t *o=plain(parent,22,22);
    static const lv_point_precise_t roof[]={{1,10},{11,2},{21,10}};
    static const lv_point_precise_t house[]={{4,9},{4,20},{9,20},{9,13},{13,13},{13,20},{18,20},{18,9}};
    static const lv_point_precise_t rays[8][2]={{{11,0},{11,3}},{{11,19},{11,22}},{{0,11},{3,11}},{{19,11},{22,11}},{{3,3},{5,5}},{{17,17},{19,19}},{{3,19},{5,17}},{{17,5},{19,3}}};
    static const lv_point_precise_t moon[]={{14,1},{8,2},{3,6},{1,12},{3,18},{8,21},{14,21},{19,18},{21,14},{16,15},{11,12},{9,7},{10,3},{14,1}};
    if(kind==0){stroke(o,roof,3,colour);stroke(o,house,8,colour);}
    else if(kind==1){ring_shape(o,6,6,11,11,colour,LV_RADIUS_CIRCLE);for(int i=0;i<8;i++)stroke(o,rays[i],2,colour);}
    else if(kind==2){lv_obj_set_width(o,28);ring_shape(o,0,4,24,14,colour,3);ring_shape(o,24,8,4,6,colour,1);}
    else stroke(o,moon,14,colour);
    return o;
}
static lv_obj_t *face_label(lv_obj_t *parent,const lv_font_t *font,uint32_t colour) {
    lv_obj_t *o=lv_label_create(parent);lv_obj_set_style_text_font(o,font,0);
    lv_obj_set_style_text_color(o,lv_color_hex(colour),0);lv_label_set_text(o,"");return o;
}
static int place_text(lv_obj_t *o,const char *s,int x,int y) {
    lv_label_set_text(o,s);lv_obj_update_layout(o);lv_obj_set_pos(o,x,y);return x+lv_obj_get_width(o);
}
static void solar_face_init(void) {
    solar_arc=lv_arc_create(lv_screen_active());lv_obj_set_size(solar_arc,410,410);lv_obj_center(solar_arc);
    lv_arc_set_rotation(solar_arc,270);lv_arc_set_bg_angles(solar_arc,0,360);lv_arc_set_range(solar_arc,0,1000);
    lv_obj_remove_style(solar_arc,NULL,LV_PART_KNOB);lv_obj_set_clickable(solar_arc,false);
    lv_obj_set_style_arc_width(solar_arc,4,LV_PART_MAIN);lv_obj_set_style_arc_width(solar_arc,4,LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(solar_arc,lv_color_hex(0x243441),LV_PART_MAIN);
    lv_obj_set_style_arc_color(solar_arc,lv_color_hex(0xdba947),LV_PART_INDICATOR);
    lv_obj_set_hidden(solar_arc,true);
    battery_row=plain(lv_screen_active(),320,34);
    lv_obj_t *battery=face_icon(battery_row,2,0x47dbb1);lv_obj_set_pos(battery,0,6);
    battery_text=face_label(battery_row,&lv_font_montserrat_32,0x47dbb1);
    flow_row=plain(lv_screen_active(),260,32);
    home_number=face_label(flow_row,&lv_font_montserrat_24,0xbdd0da);
    home_unit=face_label(flow_row,&lv_font_montserrat_14,0xbdd0da);
    house_icon=face_icon(flow_row,0,0xbdd0da);
    flow_divider=plain(flow_row,1,18);lv_obj_set_style_bg_color(flow_divider,lv_color_hex(0x45535a),0);lv_obj_set_style_bg_opa(flow_divider,LV_OPA_COVER,0);
    solar_icon=face_icon(flow_row,1,0xdba947);
    solar_number=face_label(flow_row,&lv_font_montserrat_24,0xdba947);
    solar_unit=face_label(flow_row,&lv_font_montserrat_14,0xdba947);
    moon_icon=face_icon(lv_screen_active(),3,0x718896);lv_obj_align(moon_icon,LV_ALIGN_CENTER,0,158);
    lv_obj_set_hidden(moon_icon,true);
}
static void set_visible(lv_obj_t *o,bool yes) {lv_obj_set_hidden(o,!yes);}
static void solar_face_render(bool fresh,int percent,float power,float home,float solar) {
    char battery[40],h[16],s[16],p[20];
    if(fresh&&isfinite(power))snprintf(p,sizeof p,"%+.1f kW",fabsf(power)<.05f?0.0f:-power);else strcpy(p,"-- kW");
    if(fresh&&percent>=0)snprintf(battery,sizeof battery,"%d%%  %s",percent,p);else snprintf(battery,sizeof battery,"--%%  %s",p);
    lv_obj_set_style_text_font(battery_text,&lv_font_montserrat_32,0);
    int bw=place_text(battery_text,battery,37,0);
    if(bw>270){lv_obj_set_style_text_font(battery_text,&lv_font_montserrat_28,0);bw=place_text(battery_text,battery,37,0);}lv_obj_set_width(battery_row,bw);lv_obj_align(battery_row,LV_ALIGN_CENTER,0,73);
    bool known=fresh&&isfinite(solar);
    /* Near-zero must persist for 3 minutes, with separate wake threshold. Missing data is never night. */
    int wanted=!known?-1:solar<=.03f?1:solar>=.10f?0:-1;
    if(wanted<0){solar_candidate=-1;solar_candidate_us=0;}
    else if(wanted!=solar_candidate){solar_candidate=wanted;solar_candidate_us=esp_timer_get_time();}
    else if(esp_timer_get_time()-solar_candidate_us>=180000000)solar_night=wanted;
    bool night=known&&solar_night;
    if(fresh&&isfinite(home))snprintf(h,sizeof h,"%.1f",home);else strcpy(h,"--");
    if(known)snprintf(s,sizeof s,"%.1f",solar);else strcpy(s,"--");
    int x=0;
    if(night){lv_obj_set_pos(house_icon,0,3);x=place_text(home_number,h,30,0);x=place_text(home_unit,"kW",x+3,1);}
    else {
        x=place_text(home_number,h,0,0);x=place_text(home_unit,"kW",x+3,1);
        lv_obj_set_pos(house_icon,x+7,3);x+=29;
        lv_obj_set_pos(flow_divider,x+9,5);x+=20;
        lv_obj_set_pos(solar_icon,x,3);x+=28;
        x=place_text(solar_number,s,x,0);x=place_text(solar_unit,"kW",x+3,1);
    }
    flow_width=x;lv_obj_set_width(flow_row,x);lv_obj_align(flow_row,LV_ALIGN_CENTER,0,126);
    set_visible(flow_divider,!night);set_visible(solar_icon,!night);set_visible(solar_number,!night);set_visible(solar_unit,!night);
    set_visible(moon_icon,night);set_visible(solar_arc,known&&!night);
    lv_arc_set_value(solar_arc,known?(int)lroundf(fminf(solar/PANEL_SOLAR_MAX_KW,1.0f)*1000):0);
}
