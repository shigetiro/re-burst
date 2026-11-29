// sonar-override: psov3 .text:0x8042E8C4 portability
// An unsupported boundary: starting another program from the disc has no meaning in the port, so it stops there.
void LaunchDol(LaunchDolContext *context) {
    OSPanic(__FILE__, __LINE__, "LaunchDol: starting another program from the disc is not supported");
}
