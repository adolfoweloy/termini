#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <pty.h>
#include <fcntl.h>
#include <sys/select.h>
#include <termios.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#define FONT_SIZE 12
#define MAX_LINES 1024
#define MAX_LINE_LENGTH 512

char lines[MAX_LINES][MAX_LINE_LENGTH];
int num_lines = 0;

void log_echo_state() {
    int tty_fd = open("/dev/tty", O_RDWR);
    if (tty_fd < 0) {
        perror("open /dev/tty");
        return;
    }
    
    struct termios t;
    if (tcgetattr(tty_fd, &t) != 0) {
        perror("tcgetattr");
        close(tty_fd);
        return;
    }
    
    FILE *log = fopen("/tmp/termini_echo_state.txt", "w");
    if (log) {
        fprintf(log, "ECHO is %s\n", (t.c_lflag & ECHO) ? "ENABLED" : "DISABLED");
        fclose(log);
    } else {
        perror("fopen");
    }

    close(tty_fd);
}

void append_line(const char* text) {
    if (num_lines < MAX_LINES) {
        snprintf(lines[num_lines++], MAX_LINE_LENGTH, "%s", text);
    }
}

void escape_and_append(const char* input) {
    char escaped[MAX_LINE_LENGTH * 4]; // buffer maior para acomodar escapes
    int j = 0;

    for (int i = 0; input[i] != '\0' && j < MAX_LINE_LENGTH - 4; ++i) {
        unsigned char c = input[i];
        if (c == '\n') {
            escaped[j++] = '\\';
            escaped[j++] = 'n';
        } else if (c == '\t') {
            escaped[j++] = '\\';
            escaped[j++] = 't';
        } else if (c < 0x20 || c >= 0x7f) { // não imprimível
            j += snprintf(&escaped[j], 5, "\\x%02x", c);
        } else {
            escaped[j++] = c;
        }
    }

    escaped[j] = '\0';
    append_line(escaped);
}

int create_file() {
  // Abre o arquivo /tmp/pid.txt para escrita
  FILE *file = fopen("/tmp/termini_pid.txt", "w");
  if (file == NULL) {
      perror("Error opening file");
      return 1;
  }

  // Obtém o PID do processo atual
  pid_t pid = getpid();

  // Escreve o PID no arquivo
  fprintf(file, "PID: %d\n", pid);

  // Fecha o arquivo
  fclose(file);

  printf("PID saved to /tmp/termini_pid.txt\n");
  return 0;
}

int main() {
    int master_fd;
    pid_t pid;

    struct termios term;
    struct winsize win = {24, 180, 0, 0};

    pid = forkpty(&master_fd, NULL, &term, &win);
    if (pid == -1) {
        perror("forkpty");
        return 1;
    }

    if (pid == 0) {
        printf("Initializing the shell...\n");
        int res = create_file();
        log_echo_state();
        if (res > 0) {
          return res;
        }
        execlp(getenv("SHELL"), getenv("SHELL"), NULL);
        perror("execlp");
        exit(1);
    }
    
    tcgetattr(master_fd, &term); // getting the terminal attributes
    term.c_lflag |= ECHO; // enabling echo
    tcsetattr(master_fd, TCSANOW, &term); // setting the terminal attributes

    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();

    SDL_Window* win_sdl = SDL_CreateWindow(
      "Mini Terminal",
      SDL_WINDOWPOS_CENTERED, 
      SDL_WINDOWPOS_CENTERED,
      1200, 600, SDL_WINDOW_SHOWN);
    SDL_Renderer* renderer = SDL_CreateRenderer(win_sdl, -1, SDL_RENDERER_ACCELERATED);

    TTF_Font* font = TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", FONT_SIZE);
    if (!font) {
        fprintf(stderr, "Erro ao carregar fonte: %s\n", TTF_GetError());
        return 1;
    }
    
    int running = 1;
    SDL_Event event;
    char buf[256];
    while (running) {
        // Leitura do shell
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(master_fd, &fds);
        struct timeval tv = {0, 10000}; // 10ms

        if (select(master_fd + 1, &fds, NULL, NULL, &tv) > 0) {
            ssize_t n = read(master_fd, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = '\0';
                //append_line(buf);
                escape_and_append(buf);
            }
        }

        // Eventos do SDL
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT)
                running = 0;
            else if (event.type == SDL_TEXTINPUT) {
                write(master_fd, event.text.text, strlen(event.text.text));
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.sym == SDLK_RETURN)
                    write(master_fd, "\n", 1);
                else if (event.key.keysym.sym == SDLK_BACKSPACE)
                    write(master_fd, "\x7f", 1);
            }
        }

        // Render
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        int y = 0;
        for (int i = 0; i < num_lines; ++i) {
            SDL_Surface* surface = TTF_RenderText_Solid(font, lines[i], (SDL_Color){255, 255, 255});
            SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_Rect dst = {10, y, surface->w, surface->h};
            SDL_RenderCopy(renderer, texture, NULL, &dst);
            SDL_FreeSurface(surface);
            SDL_DestroyTexture(texture);
            y += FONT_SIZE;
        }

        SDL_RenderPresent(renderer);
        SDL_Delay(10);
    }

    // Cleanup
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(win_sdl);
    TTF_CloseFont(font);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
