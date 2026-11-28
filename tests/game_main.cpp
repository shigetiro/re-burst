// The whole game in one program: its units with the port's overrides, the seams, its math library and sonarlib's
// kits, linked with every name defined. It checks that much and that the game's static constructors run, as they will
// before the port's entry (osp_link); main calls nothing of the game's and only keeps its entry, osp_game_main, in the
// program.
void osp_game_main(void);

int main() {
    void (*volatile entry)(void) = osp_game_main;
    return entry != nullptr ? 0 : 1;
}
