<p align="left">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="./Documentation/img/ELKS-Logo-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="./Documentation/img/ELKS-Logo-light.svg">
    <img alt="logo" src="./Documentation/img/ELKS-Logo-light.svg" width="224">
  </picture>
</p>

![cross](https://github.com/jbruchon/elks/workflows/cross/badge.svg)
![main](https://github.com/jbruchon/elks/workflows/main/badge.svg)


# What is ELKS?

ELKS is a project providing an early fork of the Linux OS for systems based on the Intel
IA16 architecture (16-bit processors: 8086, 8088, 80188, 80186, 80286, NEC V20, V30
and compatibles). Such systems can be ancient computers (IBM-PC XT / AT and clones)
as well as more recent SBCs, SoCs, FPGAs, as well as modern 80386+ x86 desktops.
ELKS supports networking, graphics, ia16-elf-gcc, OpenWatcom C and its own native
C compiler, and installation to HDD using both MINIX and MSDOS FAT filesystems.

**This fork adds the 1984 Mindset (M1001) and the Mindset II**, on the `mindset-port` branch.
See [how to build it for the Mindset](#building-for-the-mindset) or
[for other machines](#building-for-other-machines).

## Memory requirements

* Stock images require 512k RAM
* ELKS requires 256k RAM to run, 512k to be really useful
* No hardware MMU required
* ROM-based systems can run in 128k RAM

## Try ELKS online
You can [play with ELKS online](https://copy.sh/v86/?profile=elks) thanks to the v86 emulator. Login with "root" and no password. Go to the bin folder and try the different commands available. Try nxtetris. Start the game by pressing "n".
  
## Watch ELKS in action

- [Can an IBM PC Portable Run Linux with Ethernet?](https://www.youtube.com/watch?v=tN7DgIWkdTo) (thanks The Phintage Collector)
- [ELKS 0.9.1 and Nano-X on a 286](https://www.youtube.com/watch?v=FM1HRQYnvJk) (thanks Clean Retro Tech)
- [This Floppy Disk is a WEB SERVER](https://www.youtube.com/watch?v=efglR_2Hy4Y) (thanks Action Retro)
- [ELKS, a 16-bit no-MMU Linux on Amstrad PC 2086](https://www.youtube.com/watch?v=eooviN1SdQ8) (thanks @pawoswm-arm)
- [Booting ELKS on an old 286 MB from 1,44MB floppy](https://www.youtube.com/watch?v=6rwlqmdebxk) (thanks @xrayer)
- [Epson PC Portable Q150A / Equity LT (Nec V30 8086 - 1989)](https://youtu.be/ZDffBj6zY-w?t=687) (thanks Alejandro)
- [ELKS on ESP32 through IBM PC emulator](https://www.youtube.com/watch?v=Tr2yMjrgP8o) (thanks @fdivitto)

## Screenshots

ELKS running on QEMU
![ss1](https://github.com/ghaerr/elks/blob/master/Screenshots/ELKS_0.7.0.png)

Nano-X running on ELKS
![ss8](https://github.com/ghaerr/elks/blob/master/Screenshots/Nano-X_on_ELKS.png)

Olivetti M24 8086 CPU
![ss2](https://github.com/ghaerr/elks/blob/master/Screenshots/Olivetti_M24_8086_CPU.png)

ELKS Networking showing netstat and process list
![ss3](https://github.com/ghaerr/elks/blob/master/Screenshots/ELKS_Networking.png)

Running ELKS Basic on PC-9801UV21 (NEC V30 CPU)
![ss4](https://github.com/ghaerr/elks/blob/master/Screenshots/PC-9801UV21_V30_CPU.png)

Running Matrix and vi on multiple consoles
![ss5](https://github.com/ghaerr/elks/blob/master/Screenshots/ELKS_Matrix.jpg)

Of course Doom
![ss6](https://github.com/ghaerr/elks/blob/master/Screenshots/ELKS_Doom.png)

Telnet to an old BBS
![ss7](https://github.com/ghaerr/elks/blob/master/Screenshots/ELKS_telnet_BBS.jpg)

## Downloads

A full set of disk images are available for download, for you to try out ELKS: [Downloads](https://github.com/ghaerr/elks/releases).

## How to build

ELKS is built on Linux, macOS or Windows with WSL. The steps below are the short version,
[BUILD.md](BUILD.md) has all the details.

### Getting the source and the tools

On Ubuntu:

```bash
sudo apt-get install build-essential git wget xxd texinfo libncurses5-dev libelf-dev ncompress bison flex
```

On macOS, with the Xcode command line tools and [Homebrew](https://brew.sh):

```bash
brew install wget texinfo
```

Then get this fork and build the cross compiler. That is needed only once. It took
about 15 minutes on an Apple Silicon Mac, can take much longer on a slower computer, and
needs about 2.5 GB of disk space:

```bash
git clone -b mindset-port https://github.com/thePublicer/elks-mindset-t2k.git
cd elks-mindset-t2k
mkdir -p cross
tools/build.sh
```

In every new terminal, set up the environment first. This and all commands below are for
`bash`, in the top folder of the repository:

```bash
. ./env.sh
```

Once, in a new copy of the repository, this creates files that some of the builds need:

```bash
make defconfig
```

### Building for the Mindset

There are three configurations. Each makes a 360K floppy image, `image/fd360.img`, which
replaces the one before, so copy it first if you want to keep it.

| Configuration | Memory | What is on the floppy |
|---|---|---|
| `mindset.config` | 256K | Shell, disk tools, graphics and sound demos, the game meteors |
| `mindset-net.config` | 512K | TCP/IP over the RS-232 module: telnet, ftpd, httpd and others |
| `mindset-nanox.config` | 512K | Nano-X, the graphical desktop with windows and mouse |

For the first, or the second with its name instead:

```bash
cp mindset.config .config
make kclean
make all
```

Nano-X comes from [its own repository](https://github.com/thePublicer/microwindows-mindset),
which `buildext.sh` downloads into `extapps/`, and goes on the floppy in a last step:

```bash
cp mindset-nanox.config .config
make kclean
make all
./buildext.sh microwindows_mindset
make image
```

Two more images can be made after that:

```bash
make -C image programs          # programs.img and nanox-programs.img, for drive B
make -C image hd10mbr-mindset   # hd10mbr-mindset.img, a 10M hard disk with everything
```

To try an image, build the [Mindset_Rust](https://github.com/thePublicer/Mindset_Rust)
emulator with `cargo build --release` in a folder next to this one. It also needs the
system ROM of a Mindset, which is not included here:

```bash
MINDSET_ROM=/path/to/boot.rom ./mindset.sh
```

`boot.rom` stands for the ROM of the M1001 with 256K. Use the ROM of the Mindset II for
networking and Nano-X. Log in as `root`, there is no password, and type `nxstart` to start
Nano-X.

The port has been tested on this emulator only, not on a real Mindset yet.
[mindset.txt](Documentation/text/mindset.txt) describes how to use it: networking, graphics,
sound, Nano-X, the programs disks and installing on a hard disk.

### Building for other machines

This fork still builds ELKS for the other machines. Copy one of these configurations:

| Configuration | Machine | Result in `image/` |
|---|---|---|
| `ibmpc-1440.config` | IBM PC and compatibles | `fd1440.img` |
| `pc98-1232.config` | NEC PC-98 | `fd1232.img` |
| `philips-yes.config` | Philips :YES | `fd720.img` |
| `8018x.config` | 80C188EB boards | `romfs.bin`, for ROM |
| `necv25.config` | NEC V25 boards | `romfs.bin`, for ROM |

For the ROM systems the kernel is a second file, `elks/arch/i86/boot/Image`.
For example, for the IBM PC:

```bash
cp ibmpc-1440.config .config
make clean
make all
./qemu.sh                       # runs it, if QEMU is installed
```

Use `make clean`, after copying the configuration, whenever you change to another kind of machine, also back to the Mindset.
`make kclean` is enough between the Mindset configurations.

For other floppy sizes, a hard disk or your own choice of drivers and programs, run
`make menuconfig` before `make all`.

## Wiki

Help on how to use ELKS, as well as technical tutorials, are available on our [Wiki](https://github.com/ghaerr/elks/wiki).

## Documentation

More information is in the Documentation folder: [Index of ELKS Documentation](https://htmlpreview.github.io/?https://github.com/ghaerr/elks/blob/master/Documentation/index.html).

## Resources

Other projects and resources interesting to ELKS and our programming community:

- [8086 toolchain](https://github.com/ghaerr/8086-toolchain) A full C toolchain capable of running on Linux, macOS and natively on ELKS, featuring C compiler
and preprocessor, as86 assembler, ld86 linker, disassembler, make, and a complete C library.
- [blink16](https://github.com/ghaerr/blink16) A visual 8086 emulator and debugger capable of booting the ELKS kernel for symbolic debugging, as well as an emulator for ELKS executables.
- [Size Optimization Tricks](https://justine.lol/sizetricks/) A great article from Justine Tunney's blog showing how big things can be done without bloat.
- [gcc-ia16](https://github.com/tkchia/gcc-ia16) TK Chia's gcc compiler targeted for 8086, maintained and used for the ELKS kernel and all its applications.

## More information

Questions? Problems? Patches? Open an issue on the ELKS GitHub project!
