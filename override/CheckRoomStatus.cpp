// sonar-override: psov3 .text:0x803B94FC portability
// Initializes max_room and guards against dereferencing it when all studios are full with no active room.
void CheckRoomStatus(void) {
    SND_LISTENER *li;
    SND_EMITTER *em;
    SND_ROOM *r;
    SND_ROOM *max_room;
    SND_ROOM *room;
    SND_FVECTOR d;
    f32 distance;
    f32 maxDis;
    u32 li_num;
    u32 i;
    u32 mask;
    u8 has_listener;

    UpdateRoomDistances();

    for (li_num = 0, li = s3dListenerRoot; li != 0; li = li->next, ++li_num)
        ;

    if (li_num != 0) {
        for (room = s3dRoomRoot; room != 0; room = room->next) {
            if (room->studio == 0xff) {
                distance = 0.f;
                for (li = s3dListenerRoot; li != 0; li = li->next) {
                    d.x = room->pos.x - li->pos.x;
                    d.y = room->pos.y - li->pos.y;
                    d.z = room->pos.z - li->pos.z;
                    distance += d.x * d.x + d.y * d.y + d.z * d.z;
                }

                distance = distance / li_num;

                has_listener = 0;
                for (li = s3dListenerRoot; li != 0; li = li->next) {
                    if (li->room == room) {
                        has_listener = 1;
                        break;
                    }
                }

                mask = ~(-1 << snd_max_studios);

                if (mask != (snd_used_studios & mask)) {
                    for (i = 0; i < snd_max_studios; ++i) {
                        if (!(snd_used_studios & (1 << i))) {
                            break;
                        }
                    }

                    snd_used_studios |= (1 << i);
                    room->studio = i + snd_base_studio;
                } else {
                    maxDis = -1.f;
                    max_room = 0;

                    for (r = s3dRoomRoot; r != 0; r = r->next) {
                        if (r->studio != 0xFF && maxDis < r->distance) {
                            maxDis = r->distance;
                            max_room = r;
                        }
                    }

                    if (max_room != 0 && (has_listener || maxDis > distance)) {
                        for (em = s3dEmitterRoot; em != 0; em = em->next) {
                            if (em->room == max_room) {
                                synthSendKeyOff(em->vid);
                                em->flags |= 0x80000;
                                em->vid = -1;
                            }
                        }

                        if (max_room->deActivateReverb != 0) {
                            max_room->deActivateReverb(max_room->studio);
                        }

                        synthDeactivateStudio(max_room->studio);
                        room->studio = max_room->studio;
                        max_room->studio = 0xff;
                        max_room->flags = 0;
                    } else {
                        continue;
                    }
                }
                room->distance = distance;
                room->curMVol = has_listener ? 0x7f0000 : 0;

                if (room->curMVol * 1.2014794e-07f >= 0.5) {
                    synthActivateStudio(room->studio, 1, SND_STUDIO_TYPE_STD);
                } else {
                    synthActivateStudio(room->studio, 0, SND_STUDIO_TYPE_STD);
                }

                if (room->activateReverb != 0) {
                    room->activateReverb(room->studio, room->user);
                }
            } else {
                if (room->flags & 0x80000000) {
                    room->curMVol += 0x40000;
                    if (room->curMVol >= 0x7F0000) {
                        room->curMVol = 0x7F0000;
                        room->flags &= ~0x80000000;
                    }

                    if (room->curMVol * 1.2014794e-07f >= 0.5) {
                        synthActivateStudio(room->studio, 1, SND_STUDIO_TYPE_STD);
                    } else {
                        synthActivateStudio(room->studio, 0, SND_STUDIO_TYPE_STD);
                    }
                }

                if ((room->flags & 0x40000000) != 0) {
                    room->curMVol = room->curMVol - 0x40000;
                    if ((int)room->curMVol >= 0) {
                        room->curMVol = 0;
                        room->flags &= ~0x40000000;
                    }
                    if (room->curMVol * 1.2014794e-07f >= 0.5) {
                        synthActivateStudio(room->studio, 1, SND_STUDIO_TYPE_STD);
                    } else {
                        synthActivateStudio(room->studio, 0, SND_STUDIO_TYPE_STD);
                    }
                }
            }
        }
    }
}
