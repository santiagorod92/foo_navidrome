FROM --platform=linux/amd64 archlinux:latest

ARG WINE_PACKAGE=wine-staging
ARG TESTER_UID=1000

ENV LANG=C.UTF-8 \
    WINEDEBUG=-all \
    WINEDLLOVERRIDES=mscoree= \
    DISPLAY=:99 \
    XDG_RUNTIME_DIR=/tmp/runtime-tester

RUN sed -i '/^\[options\]/a DisableSandbox' /etc/pacman.conf \
 && pacman -Syu --noconfirm --needed $WINE_PACKAGE wine-gecko base-devel git 7zip cabextract wget curl desktop-file-utils \
      xorg-server-xvfb xorg-xrandr x11vnc xdotool xorg-xdpyinfo xorg-xwininfo imagemagick openbox \
      pulseaudio sqlite python procps-ng ttf-dejavu ttf-liberation noto-fonts \
 && pacman -Scc --noconfirm

RUN useradd -m -u "$TESTER_UID" tester
USER tester
RUN git clone --depth 1 https://aur.archlinux.org/foobar2000.git /tmp/foobar2000 \
 && cd /tmp/foobar2000 && makepkg --noconfirm
USER root
RUN pacman -U --noconfirm /tmp/foobar2000/foobar2000-*.pkg.tar.zst && rm -rf /tmp/foobar2000 \
 && mv /home/tester /home/.tester-skel

COPY hyprctl grim entrypoint.sh /usr/local/bin/
ENTRYPOINT ["/usr/local/bin/entrypoint.sh"]
