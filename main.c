#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pty.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/select.h>

// constants defining the terminal size and font size
#define FONT_SIZE 12
#define MAX_LINES 1024
#define MAX_LINE_LENGTH 256

// yes, global variables to hold the terminal lines and their count
char lines[MAX_LINES][MAX_LINE_LENGTH];
int num_lines = 0;
int line_position = 0;
char line_buffer[MAX_LINE_LENGTH];
/** 
 * This function creates a PID file to store the process ID of the running terminal application.
 * This function is useful for allowing other processes or scripts to easily find and interact 
 * with the running instance of the program by reading its PID from the known file location.
*/
int create_pid_file();

/** Appends a line of text to the lines buffer. 
 * see the global variable lines declaration above.
*/
void append_line_to_lines_buffer(const char* text);

/** Escapes special characters in the input text and appends it to the lines buffer. */
void escape_and_append(const char* input);

int main() {

    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();

    int width = 1200;
    int height = 600;
    
    // Initialize the SDL window and renderer
    SDL_Window* win_sdl = SDL_CreateWindow(
      "Mini Terminal",
      SDL_WINDOWPOS_CENTERED, 
      SDL_WINDOWPOS_CENTERED,
      width, height, SDL_WINDOW_SHOWN);
    SDL_Renderer* renderer = SDL_CreateRenderer(win_sdl, -1, SDL_RENDERER_ACCELERATED);
    TTF_Font* font = TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", FONT_SIZE);
    
    if (!font) {
        fprintf(stderr, "Erro ao carregar fonte: %s\n", TTF_GetError());
        return 1;
    }

    // variables needed for the pseudo-terminal (pty) initialisation
    int primary_fd;  // primary file descriptor for the pseudo-terminal
    pid_t pid;      // Process ID of the child process

    // termios is a datastructure that holds terminal attributes
    // and settings, such as input/output modes, control modes, etc.
    struct termios term;

    // Initialize the terminal attributes
    struct winsize win = { .ws_col = width / 8, .ws_row = height / 24, .ws_xpixel = width, .ws_ypixel = height };

    // create a pseudo-terminal (pty)
    pid = forkpty(&primary_fd, NULL, &term, &win);
    if (pid == -1) {
        perror("Error creating pseudo-terminal");
        return 1;
    }

    // Execute the shell in the child process
    if (pid == 0) {
        // at this point, the child process is bound to the secondary end of the pty
        // This means that stdin/stdout/stderr of the child process will be connected to the pty
        // and the following code writes to stdout of the pty.
        printf("Initializing the shell...\n");

        int res = create_pid_file();
        // log_echo_state();

        if (res > 0) {
          return res;
        }

        // this replaces the child process completely with the shell set in the environment
        execlp(getenv("SHELL"), getenv("SHELL"), NULL);

        // If execlp fails, handle the error. Notice that if execlp succeeds, then this line will not be executed.
        // because the current process image was replaced by the shell.
        perror("execlp");
        exit(1);
    }

    // this is code that runs in the parent process (the terminal emulator)
    int running = 1;
    SDL_Event event;
    char buf[256];

    while (running) {

        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(primary_fd, &fds);
        struct timeval tv = {0, 10000}; // 10ms
        
        // reading the shell output from the primary file descriptor
        if (select(primary_fd + 1, &fds, NULL, NULL, &tv) > 0) {
            ssize_t n = read(primary_fd, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = '\0';
                escape_and_append(buf);
            }
        }

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = 0;
            } else if (event.type == SDL_TEXTINPUT) {
                write(primary_fd, event.text.text, strlen(event.text.text));
            } else if (event.type == SDL_KEYDOWN) {
                if ((event.key.keysym.mod & KMOD_CTRL) && event.key.keysym.sym == SDLK_c) {
                    running = 0;
                } else if (event.key.keysym.sym == SDLK_RETURN) {
                    write(primary_fd, "\n", 1);
                } else if (event.key.keysym.sym == SDLK_BACKSPACE) {
                    write(primary_fd, "\x7f", 1);
                }
            }
        }
        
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

    TTF_CloseFont(font);
    TTF_Quit();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(win_sdl);
    SDL_Quit();
    return 0;
}

int create_pid_file() {
    // Creates a file to store the PID of the process
    FILE *file = fopen("/tmp/termini_pid.txt", "w");
    if (file == NULL) {
        perror("Error opening file");
        return 1;
    }

    // Get the current process ID
    pid_t pid = getpid();

    // Write the PID to the file
    fprintf(file, "PID: %d\n", pid);

    // Close the file
    fclose(file);

    printf("PID saved to /tmp/termini_pid.txt\n");
    return 0;
}

void append_line_to_lines_buffer(const char* text) {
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
    append_line_to_lines_buffer(escaped);
}