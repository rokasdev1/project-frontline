/* Isolated test bridge; absent from production WASM. */
#include "../src/platform/platform_web.c"
WASM_EXPORT("qa_scene") void qa_scene(int scene){
 GameState*g=g_game;g->cfg.map_id=(MapId)fl_clampi(scene,0,4);game_start_battle(g);
 npc_pool_reset(&g->npcs);g->defender_alive=0;g->cfg.benchmark_mode=true;g->screen=SCREEN_PLAYING;
 g->banner_timer=0;memset(g->feed,0,sizeof(g->feed));
 Player*p=&g->player;p->x=46.5f;p->y=scene==0?60.5f:(scene==1?57.5f:(scene==2?71.5f:54.5f));
 if(scene==4){p->x=56.5f;p->y=70.5f;}
 p->yaw=-FL_HALF_PI;p->pitch=.08f;p->pos_z=0;p->eye_z=.6f;p->weapon=WEAP_SMG;p->switch_t=0;
 for(int w=0;w<WEAP_COUNT;w++)p->weapon_unlocked[w]=true;
 g->map_rev++;
}
WASM_EXPORT("qa_weapon") void qa_weapon(int w){g_game->player.weapon=(WeaponId)fl_clampi(w,0,WEAP_COUNT-1);g_game->player.switch_t=0;}
