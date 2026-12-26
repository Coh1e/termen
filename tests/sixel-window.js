function paint() {
    tty.write("\x1b[?25l\x1b[2J\x1b[H\x1bP7;1q#15!4~$#3@");
    tty.write("\x1b\\");
}
tty.onResize(paint);
paint();
setTimeout(() => exit(0), 1200);
