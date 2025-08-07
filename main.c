#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pty.h>
#include <termios.h>
#include <sys/ioctl.h>

/** 
 * This function creates a PID file to store the process ID of the running terminal application.
 * This function is useful for allowing other processes or scripts to easily find and interact 
 * with the running instance of the program by reading its PID from the known file location.
*/
int create_pid_file();

int main() {

    SDL_Init(SDL_INIT_VIDEO);

    int width = 1200;
    int height = 600;
    
    SDL_Window* win_sdl = SDL_CreateWindow(
      "Mini Terminal",
      SDL_WINDOWPOS_CENTERED, 
      SDL_WINDOWPOS_CENTERED,
      width, height, SDL_WINDOW_SHOWN);

    
    int master_fd;  // Master file descriptor for the pseudo-terminal
    pid_t pid;      // Process ID of the child process

    // termios is a datastructure that holds terminal attributes
    // and settings, such as input/output modes, control modes, etc.
    struct termios term;

    // Initialize the terminal attributes
    struct winsize win = { .ws_col = width / 8, .ws_row = height / 24, .ws_xpixel = width, .ws_ypixel = height };

    // create a pseudo-terminal (pty)
    pid = forkpty(&master_fd, NULL, &term, &win);
    if (pid == -1) {
        perror("Error creating pseudo-terminal");
        return 1;
    }

    // Execute the shell in the child process
    if (pid == 0) {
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

    int running = 1;
    SDL_Event event;
    while (running) {

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = 0;
            } else if (event.type == SDL_KEYDOWN) {
                if ((event.key.keysym.mod & KMOD_CTRL) && event.key.keysym.sym == SDLK_c) {
                    running = 0;
                }
            }
        }
        
        SDL_Delay(10);
    }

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

