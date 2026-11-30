// sonar-override: psov3 .text:0x80019038 portability
// The word at this + 0x2E0, pad_2E0 at the console's offsets, is cleared through that offset; on the host the
// members before it hold pointers of eight bytes, so the write would land in another member. pad_2E0 is
// cleared. Retired when the decomp writes the member (pso-decomp-puns-e8000a1d.md). Everything else is the
// game's.
#include <string.h>

TObjChara::TObjChara(TObject *parent) : TObjMotion(parent) {
    s32 i;
    s32 j;
    this->ground_cache = &this->ground_candidates;
    this->mode = 0;
    reset_motion_fields();
    this->stat_block = NULL;
    this->target = NULL;
    this->controller_input = NULL;
    this->attack_params = NULL;
    this->param_block = NULL;
    this->tp_bonus = 0;
    this->hp_bonus = 0;
    this->tp = 0;
    this->hp = 0;
    this->tpmax = 0;
    this->hpmax = 0;
    this->kill_count = 0;
    this->atp = 0;
    this->base_atp = 0;
    this->atp_range = 0;
    this->base_atp_range = 0;
    this->evp = 0;
    this->base_evp = 0;
    this->dfp = 0;
    this->base_dfp = 0;
    this->lck = 0;
    this->ata = 0;
    memset(this->pad_2E0, 0, sizeof(this->pad_2E0));
    this->element_attack[4] = 0;
    this->element_attack[3] = 0;
    this->element_attack[2] = 0;
    this->element_attack[1] = 0;
    this->element_attack[0] = 0;
    this->element_resist[4] = 0;
    this->element_resist[3] = 0;
    this->element_resist[2] = 0;
    this->element_resist[1] = 0;
    this->element_resist[0] = 0;
    this->rng.set_seed(this->entity_id);
    this->target_attribute_mask = 0;
    this->add_flags_2e4(0);
    this->control_state = 0;
    this->owner_entity_id = 0xFFFF;
    for (i = 0; i < 3; i++) {
        attack_attributes[i].area = 0;
        attack_attributes[i].percent = 0;
    }
    for (j = 0; j < 5; j++) {
        this->status_effects[j].clear();
    }
    special_kind = 0;
    special_power = 0;
    local_attacker_id = 0xFFFF;
    TObjPlayer::clear_s16_arrays(this);
    this->low_game_flags = 0;
    obj_setField96_1(this);
    clear_immunity_flags();
}
