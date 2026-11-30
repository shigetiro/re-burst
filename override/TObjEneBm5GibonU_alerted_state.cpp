// sonar-override: psov3 .text:0x800D00F0 portability
// On waking the enemy asks for its action 4, written to this + 0xB8, its requested_action at the console's
// offsets; on the host the members before it hold pointers of eight bytes, so the write would land in another
// member. It is written as requested_action. The second substate assignment follows `return; return;`, which the
// console's compiler drops: its one conversion is the first's (800D015C), and on the host the dead one is never run.
// Retired when the decomp writes the member (pso-decomp-puns-e8000a1d.md). Everything else is the game's.

void TObjEneBm5GibonU::alerted_state(s32 msg) {
  switch (msg)
  {
    case 4:
      this->requested_action = 4;
      this->set_next_mode(5);
      (this->set_intangible());
      this->substate = (s32) (((s32) (60.0f * this->random_ratio())) + 0xA);
      return;
      return;
      this->substate = (s32) (((s32) (60.0f * this->random_ratio())) + 0xA);
    case 3:
      if ((this->substate) <= 0)
    {
      this->set_anim_by_state();
    }
    case 5:
      return;
    case 0:
      this->substate = (s32) ((this->substate) - 1);
      this->play_sound_variant();
      this->advance_animation();
      (this->update_ground_contact());
      (this->update_body_colliders());
      break;
  }
}
