#include "../src/core/game.h"
#include "../src/core/render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x,msg) do{if(!(x)){fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,msg);return 1;}}while(0)
static int groups=0;
static GameState* fixture(MapId id){BattleConfig c;config_set_defaults(&c);c.map_id=id;c.headless_mode=true;c.npc_override=20;GameState*g=calloc(1,sizeof(*g));game_init(g,&c);return g;}
static int maps(void){
 GameMap*m=calloc(1,sizeof(*m));CHECK(m,"allocation");
 for(int id=0;id<MAP_COUNT;id++)for(int seed=1;seed<4;seed++){
  map_build(m,(MapId)id,seed,0);CHECK(m->door_count==0&&m->vehicle_spawn_count==0,"no blast doors or vehicles");CHECK(m->obj_count==3,"three sabotage targets");
  int x=(int)m->attacker_spawns[0].x,y=(int)m->attacker_spawns[0].y;CHECK(map_is_walkable(m,x,y),"insertion walkable");
  for(int o=0;o<3;o++){
   CHECK(map_is_walkable(m,(int)m->objectives[o].x,(int)m->objectives[o].y),"target walkable");
   CHECK(m->flow_dist[o][y*MAP_W+x]!=0xffff,"insertion reaches each target");
  }
  for(int yy=0;yy<m->height;yy++)for(int xx=0;xx<m->width;xx++)CHECK(m->cells[yy*MAP_W+xx].flags&CELL_FLAG_INDOOR,"entire map indoors");
 }
 free(m);puts("PASS five indoor maps / three seeds / objective connectivity / no doors");groups++;return 0;
}
static int mission(void){
 GameState*g=fixture(MAP_FORTRESS);CHECK(g,"allocation");
 CHECK(g->attacker_alive==0&&g->defender_alive==20,"lone player versus finite guards");
 for(int i=0;i<g->npcs.count;i++)CHECK(g->npcs.side[i]==SIDE_DEFENDER,"no friendly soldiers");
 npc_pool_reset(&g->npcs);g->defender_alive=0;PlatformInput in={0};
 for(int o=0;o<3;o++){
  Objective*q=&g->map.objectives[o];g->player.x=q->x;g->player.y=q->y;g->player.vx=g->player.vy=0;g->player.pos_z=map_floor_height(map_at(&g->map,(int)q->x,(int)q->y));
  in.keys[KEY_E]=true;for(int t=0;t<45;t++)game_step_simulation(g,&in,FIXED_DT);
  CHECK(q->owner==SIDE_DEFENDER,"brief hold does not instantly complete sabotage");
  in.keys[KEY_E]=false;game_step_simulation(g,&in,FIXED_DT);CHECK(g->interaction_t==0,"releasing E resets progress");
  in.keys[KEY_E]=true;for(int t=0;t<115;t++)game_step_simulation(g,&in,FIXED_DT);
  CHECK(q->owner==SIDE_ATTACKER,"hold E completes sabotage");
 }
 CHECK(g->objectives_done==3&&g->screen==SCREEN_PLAYING,"all targets require extraction");
 g->player.x=g->extraction.x;g->player.y=g->extraction.y;in.keys[KEY_E]=false;game_step_simulation(g,&in,FIXED_DT);
 CHECK(g->screen==SCREEN_VICTORY,"insertion triggers extraction victory");
 game_start_battle(g);g->screen=SCREEN_PLAYING;game_damage_player(g,1000,g->player.x+2,g->player.y);
 for(int t=0;t<100;t++)game_step_simulation(g,&in,FIXED_DT);CHECK(g->screen==SCREEN_DEFEAT&&!g->player.alive,"death ends solo mission");
 game_shutdown(g);free(g);puts("PASS sabotage hold/reset, ordered progress, extraction, permadeath/retry");groups++;return 0;
}
static int guards(void){
 GameState*g=fixture(MAP_SIGNALS);PlatformInput in={0};
 float first=g->npcs.x[0];for(int t=0;t<300;t++)game_step_simulation(g,&in,FIXED_DT);
 CHECK(g->npcs.count==20,"no reinforcement spawning");
 for(int i=0;i<g->npcs.count;i++)CHECK(isfinite(g->npcs.x[i])&&map_is_walkable(&g->map,(int)g->npcs.x[i],(int)g->npcs.y[i]),"guards remain finite and out of solid cells");
 (void)first;
 game_start_battle(g);g->player.weapon=WEAP_PISTOL;g->player.fire_cd=g->player.switch_t=0;in.mouse_left_pressed=true;
 game_step_simulation(g,&in,FIXED_DT);CHECK(g->alarm&&g->player.shots_fired==1,"gunfire alerts security");
 npc_pool_reset(&g->npcs);int n=npc_spawn(&g->npcs,SIDE_DEFENDER,g->player.x,g->player.y-5,0,WEAP_SMG,0,0);npc_rebuild_spatial(&g->npcs);bool head=false;
 CHECK(npc_raycast_hit(&g->npcs,g->player.x,g->player.y,0,-1,10,SIDE_ATTACKER,-1,NULL,&head,0,.6f)==n&&!head,"torso hit not automatic headshot");
 CHECK(npc_raycast_hit(&g->npcs,g->player.x,g->player.y,0,-1,10,SIDE_ATTACKER,-1,NULL,&head,atan2f(.4f,5),.6f)==n&&head,"height-correct headshot");
 game_shutdown(g);free(g);puts("PASS finite patrols, no reinforcements, alarm and ballistic hit heights");groups++;return 0;
}
static int rendering_audio(void){
 GameState*g=fixture(MAP_FORTRESS);Renderer*r=calloc(1,sizeof(*r));CHECK(r,"renderer allocation");
 g->banner_timer=0;g->player.kill_popup_t=0;g->player.switch_t=0;
 for(int res=0;res<3;res++){int w,h;config_res_dims(res,&w,&h);renderer_init(r,w,h);
  for(int gun=0;gun<WEAP_COUNT;gun++)for(int aim=0;aim<2;aim++)for(int fire=0;fire<2;fire++){
   g->player.weapon=(WeaponId)gun;g->player.aiming=aim;g->player.flash_t=fire?.06f:0;renderer_draw_hud_only(r,g);
   for(int y=h/2-12;y<h/2+6;y++)for(int x=w/2-20;x<w/2+20;x++){
    if(abs(x-w/2)<=12&&abs(y-h/2)<=12)continue;CHECK(!r->fb[y*w+x],"weapon sight clearance");}
  }
 }
 int16_t pcm[4096];audio_mix(&g->audio,pcm,2048);long energy=0;for(int i=0;i<4096;i++)energy+=abs(pcm[i]);CHECK(energy>0,"synthesized ambient audio non-silent");
 for(int id=0;id<5;id++){g->cfg.map_id=(MapId)id;game_start_battle(g);g->screen=SCREEN_PLAYING;g->player.weapon=WEAP_SMG;g->player.switch_t=0;renderer_resize(r,480,270);renderer_draw_frame(r,g);char f[64];snprintf(f,64,"build/indoor-%d.ppm",id);CHECK(renderer_save_ppm(r,f),"native visual frame");}
 game_shutdown(g);free(g);free(r);puts("PASS 84 weapon poses, procedural audio, all-five native render smoke checks");groups++;return 0;
}
int main(void){if(maps()||mission()||guards()||rendering_audio())return 1;printf("ALL %d SOLO INFILTRATION TEST GROUPS PASS\n",groups);return 0;}
