// sonar-override: psov3 .text:0x8042AAA0 seam
// The broadband adapter's set-up, on a host that has none: the console's path when the adapter's ID does not answer.
// The two queues start as the original starts them, so the network's other functions find them; no register of the
// serial interface is touched and no EXI channel is locked. The network on the host's sockets is step 14's (sonarlib's
// docs/roadmap.md, Project OSP).
s32 init_bba_exi_adapter(s32 nego_mode) {
    static int said;
    (void)nego_mode;
    OSInitThreadQueue(&network_thread_queue);
    OSInitMessageQueue(&bba_state.queue, bba_state.queue_msgs, 10);
    if (!said) {
        said = 1;
        OSReport("init_bba_exi_adapter: the host has no broadband adapter\n");
    }
    return -1;
}
