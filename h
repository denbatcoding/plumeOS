#!/bin/bash
# Сборка тестового ISO plumeOS (Ubuntu 24.04 + KDE Plasma). Запускать от root на Ubuntu 24.04.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
W=${W:-/var/tmp/plume}; R=$W/root; I=$W/iso
OUT=${OUT:-$PWD/plumeOS-0.1.iso}
M=http://archive.ubuntu.com/ubuntu

apt-get update
apt-get install -y debootstrap squashfs-tools xorriso grub-pc-bin grub-efi-amd64-bin grub-common mtools

rm -rf "$W"; mkdir -p "$R" "$I/casper" "$I/boot/grub"
debootstrap --variant=minbase noble "$R" "$M"
cat > "$R/etc/apt/sources.list" <<E
deb $M noble main restricted universe multiverse
deb $M noble-updates main restricted universe multiverse
deb http://security.ubuntu.com/ubuntu noble-security main restricted universe multiverse
E
cp /etc/resolv.conf "$R/etc/resolv.conf"
trap 'umount -R "$R/dev" "$R/proc" "$R/sys" 2>/dev/null || true' EXIT
mount --rbind /dev "$R/dev"; mount --make-rslave "$R/dev"
mount -t proc proc "$R/proc"; mount -t sysfs sys "$R/sys"
printf '#!/bin/sh\nexit 101\n' > "$R/usr/sbin/policy-rc.d"; chmod +x "$R/usr/sbin/policy-rc.d"

chroot "$R" apt-get update
chroot "$R" apt-get -y dist-upgrade
chroot "$R" apt-get install -y --no-install-recommends \
  linux-image-virtual casper initramfs-tools systemd-sysv sudo dbus-x11 locales \
  xorg sddm sddm-theme-breeze plasma-desktop plasma-workspace kwin-x11 systemsettings breeze \
  plasma-nm plasma-pa kscreen konsole dolphin kate falkon kde-config-sddm \
  network-manager pipewire-audio wireplumber ca-certificates \
  spice-vdagent qemu-guest-agent open-vm-tools-desktop virtualbox-guest-x11 \
  zram-tools fonts-noto-core fonts-roboto-unhinted language-pack-ru language-pack-kde-ru
# модули ядра modules-extra должны быть от той же версии, что и ядро
chroot "$R" sh -c 'v=$(ls /lib/modules | sort -V | tail -1); apt-get install -y linux-modules-extra-$v'

chroot "$R" locale-gen ru_RU.UTF-8 en_US.UTF-8
echo 'LANG=ru_RU.UTF-8' > "$R/etc/default/locale"
printf 'XKBLAYOUT="us,ru"\nXKBOPTIONS="grp:alt_shift_toggle"\n' > "$R/etc/default/keyboard"
ln -sf /usr/share/zoneinfo/Europe/Moscow "$R/etc/localtime"

cat > "$R/etc/casper.conf" <<E
export USERNAME="plume"
export USERFULLNAME="plumeOS"
export HOST="plumeos"
export BUILD_SYSTEM="Ubuntu"
export FLAVOUR="plumeOS"
E
mkdir -p "$R/etc/sddm.conf.d" "$R/etc/xdg/autostart" "$R/usr/share/plumeos"
printf '[Autologin]\nUser=plume\nSession=plasma\n[Theme]\nCurrent=breeze\n' > "$R/etc/sddm.conf.d/plume.conf"

cat > "$R/etc/xdg/kdeglobals" <<E
[General]
ColorScheme=BreezeDark
AccentColor=190,120,230
[KDE]
LookAndFeelPackage=org.kde.breezedark.desktop
[Icons]
Theme=breeze-dark
E
printf '[Layout]\nUse=true\nLayoutList=us,ru\nOptions=grp:alt_shift_toggle\nResetOldOptions=true\n' > "$R/etc/xdg/kxkbrc"
printf '[Daemon]\nAutolock=false\nLockOnResume=false\n' > "$R/etc/xdg/kscreenlockerrc"
printf '[Formats]\nLANG=ru_RU.UTF-8\n[Translations]\nLANGUAGE=ru\n' > "$R/etc/xdg/plasma-localerc"

cat > "$R/usr/share/plumeos/wallpaper.svg" <<E
<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080">
<rect width="1920" height="1080" fill="#19111f"/>
<circle cx="1250" cy="360" r="290" fill="#3b2d45"/>
<rect x="800" y="640" width="700" height="290" rx="145" transform="rotate(-28 1150 785)" fill="#e6b4ff" opacity=".35"/>
<rect x="640" y="380" width="280" height="280" rx="95" transform="rotate(18 780 520)" fill="#ffb68c" opacity=".6"/>
<circle cx="1530" cy="650" r="105" fill="#c4ec8a" opacity=".65"/>
<text x="90" y="160" font-family="Roboto" font-size="90" font-weight="900" fill="#e6b4ff">plumeOS</text>
</svg>
E
cat > "$R/usr/share/plumeos/first-run.sh" <<'E'
#!/bin/sh
[ -e "$HOME/.plume-done" ] && exit 0
sleep 5
plasma-apply-colorscheme BreezeDark
plasma-apply-wallpaperimage /usr/share/plumeos/wallpaper.svg && touch "$HOME/.plume-done"
E
chmod +x "$R/usr/share/plumeos/first-run.sh"
printf '[Desktop Entry]\nType=Application\nName=plumeOS first run\nExec=/usr/share/plumeos/first-run.sh\n' > "$R/etc/xdg/autostart/plume-first.desktop"
printf 'ALGO=zstd\nPERCENT=50\n' > "$R/etc/default/zramswap"
printf 'network:\n  version: 2\n  renderer: NetworkManager\n' > "$R/etc/netplan/01-nm.yaml"
chmod 600 "$R/etc/netplan/01-nm.yaml"
chroot "$R" systemctl enable NetworkManager sddm

rm "$R/usr/sbin/policy-rc.d"
chroot "$R" update-initramfs -u
chroot "$R" apt-get clean
rm -rf "$R"/var/lib/apt/lists/* "$R"/tmp/*
: > "$R/etc/machine-id"
ln -sf /run/systemd/resolve/stub-resolv.conf "$R/etc/resolv.conf"
umount -R "$R/dev" "$R/proc" "$R/sys"; trap - EXIT

cp "$(ls "$R"/boot/vmlinuz-* | sort -V | tail -1)" "$I/casper/vmlinuz"
cp "$(ls "$R"/boot/initrd.img-* | sort -V | tail -1)" "$I/casper/initrd"
mksquashfs "$R" "$I/casper/filesystem.squashfs" -comp zstd -e boot -noappend -no-progress
cat > "$I/boot/grub/grub.cfg" <<E
set default=0
set timeout=5
menuentry "plumeOS" {
  linux /casper/vmlinuz boot=casper quiet splash ---
  initrd /casper/initrd
}
menuentry "plumeOS (безопасный режим видео)" {
  linux /casper/vmlinuz boot=casper nomodeset ---
  initrd /casper/initrd
}
E
grub-mkrescue -o "$OUT" "$I" -- -volid PLUMEOS
echo BUILD-OK; ls -lh "$OUT"
