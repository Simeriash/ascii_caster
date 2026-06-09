#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <math.h>
#include <string.h>
#include <errno.h>

#define FOV (M_PI / 3.0)   // 60 degrees

// === Player ===
struct Player {
    double x, y;
    double dir;
} player;

// === Map ===
char **map = NULL;
int map_w = 0, map_h = 0;

// === Terminal raw mode ===
struct termios orig_termios;

void disable_raw_mode() {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enable_raw_mode() {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(disable_raw_mode);

    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);
}

// === Error handling ===
void fatal_error(const char *msg) {
    fprintf(stderr, "Error: %s\n", msg);
    if (map) {
        for (int i = 0; i < map_h; i++) free(map[i]);
        free(map);
    }
    exit(EXIT_FAILURE);
}

// === Mini-map rendering ===
void render_minimap(void) {
    printf("\nMini-map:\n");
    for (int y = 0; y < map_h; y++) {
        for (int x = 0; x < map_w; x++) {
            if ((int)player.x == x && (int)player.y == y) {
                // Player orientation arrow
                if (fabs(cos(player.dir)) > fabs(sin(player.dir))) {
                    if (cos(player.dir) > 0) printf(">");
                    else printf("<");
                } else {
                    if (sin(player.dir) > 0) printf("v");
                    else printf("^");
                }
            } else if (map[y][x] == '1') {
                printf("#"); // wall
            } else {
                printf(" "); // empty space
            }
        }
        printf("\n");
    }
}

// === Map parsing ===
void load_map(const char *filename) {
    FILE *f = fopen(filename, "r");
    if (!f) fatal_error(strerror(errno));

    char line[1024];
    int capacity = 16;
    map = malloc(sizeof(char*) * capacity);

    int player_found = 0;
    while (fgets(line, sizeof(line), f)) {
        int len = strlen(line);
        if (line[len-1] == '\n') line[len-1] = '\0';
        if (strlen(line) == 0) fatal_error("Empty line in map");

        if (map_h >= capacity) {
            capacity *= 2;
            map = realloc(map, sizeof(char*) * capacity);
        }
        map[map_h] = strdup(line);
        map_w = strlen(line);

        for (int i = 0; i < map_w; i++) {
            char c = line[i];
            if (c != '0' && c != '1' && c != 'N' && c != 'S' && c != 'E' && c != 'W')
                fatal_error("Invalid character in map");

            if (c == 'N' || c == 'S' || c == 'E' || c == 'W') {
                if (player_found) fatal_error("Multiple players in map");
                player_found = 1;
                player.x = i + 0.5;
                player.y = map_h + 0.5;
                if (c == 'N') player.dir = -M_PI/2;
                if (c == 'S') player.dir = M_PI/2;
                if (c == 'E') player.dir = 0;
                if (c == 'W') player.dir = M_PI;
                map[map_h][i] = '0'; // replace with empty space
            }
        }
        map_h++;
    }
    fclose(f);

    if (!player_found) fatal_error("No player found in map");

    // Check borders closed
    for (int x = 0; x < map_w; x++) {
        if (map[0][x] == '0' || map[map_h-1][x] == '0')
            fatal_error("Map not closed vertically");
    }
    for (int y = 0; y < map_h; y++) {
        if (map[y][0] == '0' || map[y][map_w-1] == '0')
            fatal_error("Map not closed horizontally");
    }
}

// === Raycasting ===
int is_wall(int mx, int my) {
    if (mx < 0 || my < 0 || mx >= map_w || my >= map_h) return 1;
    return map[my][mx] == '1';
}

void render_frame(int width, int height) {
    printf("\033[H");
    for (int col = 0; col < width; col++) {
        double ray_angle = player.dir - FOV/2 + (col/(double)width)*FOV;
        double dx = cos(ray_angle);
        double dy = sin(ray_angle);

        double dist = 0;
        double step = 0.05;
        while (1) {
            int mx = (int)(player.x + dx*dist);
            int my = (int)(player.y + dy*dist);
            if (is_wall(mx, my)) break;
            dist += step;
        }

        int wall_height = (int)(height / dist);
        char wall_char = dist < 1.5 ? '@' : dist < 3 ? '#' : dist < 5 ? 'x' : '.';

        for (int row = 0; row < height; row++) {
            if (row < (height - wall_height)/2) printf(" ");
            else if (row < (height + wall_height)/2) printf("%c", wall_char);
            else printf(".");
        }
        printf("\n");
    }
}

// === Collision check ===
int can_move(double new_x, double new_y) {
    int mx = (int)new_x;
    int my = (int)new_y;
    if (mx < 0 || my < 0 || mx >= map_w || my >= map_h) return 0;
    return map[my][mx] != '1';
}

// === Input with collision detection ===
void handle_input() {
    char c;
    if (read(STDIN_FILENO, &c, 1) == 1) {
        double nx, ny;
        if (c == 'w') {
            nx = player.x + cos(player.dir)*0.2;
            ny = player.y + sin(player.dir)*0.2;
            if (can_move(nx, ny)) { player.x = nx; player.y = ny; }
        }
        if (c == 's') {
            nx = player.x - cos(player.dir)*0.2;
            ny = player.y - sin(player.dir)*0.2;
            if (can_move(nx, ny)) { player.x = nx; player.y = ny; }
        }
        if (c == 'a') { player.dir -= 0.1; }
        if (c == 'd') { player.dir += 0.1; }
        if (c == 'q') exit(0);
    }
}

// === Main ===
int main(int argc, char **argv) {
    if (argc != 2) fatal_error("Usage: ./ft_ascii_caster file.map");
    load_map(argv[1]);

    enable_raw_mode();
    printf("\033[2J");

    while (1) {
        handle_input();
        render_frame(40, 80);
		render_minimap();   // show mini-map below the 3D view
        usleep(50000);
    }
    return 0;
}

