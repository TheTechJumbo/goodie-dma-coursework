# ELE430 CPU, bus and DMA simulator

This C program simulates CPU caches and DMA engines competing for a shared memory bus. **Linux Mint 22 with GCC 13 is the coursework baseline.** Use the lab image for submission checks and measurements you plan to compare with the saved results.

## Linux Mint 22

If you are setting up your own Mint 22 machine, install the tools once. The lab image may already have them.

```sh
sudo apt update
sudo apt install build-essential gcc-13 python3 coreutils
```

From the repository root, build and run a short single-CPU example.

```sh
cd codebase
make clean
make CC=gcc-13
./dma-sim -n 1 -D 0 -q 8 -p fifo -t 2 -S 0
make test CC=gcc-13
```

The example runs for two seconds and prints a final summary. The tests include a run with a one-slot queue under heavy contention to check that shutdown completes. On another Linux distribution, install GCC, GNU make, GNU binutils, Python 3 and GNU coreutils through its package manager. Use `make CC=gcc` and `make test CC=gcc` if the compiler is installed as `gcc`. Clean before switching compilers.

## macOS via Docker

The current source uses `pthread_condattr_setclock` and `clock_nanosleep`, which the macOS SDK does not provide. The tests also use GNU linker wrapping. A Linux container lets you run the existing build and tests from a Mac.

Start Docker Desktop. From the repository root, open an Ubuntu 24.04 container. The source mount is read-only and the build runs on a copy inside the container.

```sh
docker run --rm -it --mount "type=bind,source=$PWD/codebase,target=/src,readonly" ubuntu:24.04 bash
```

Inside the container, run the following. The container and its build are removed when you exit.

```sh
apt-get update
apt-get install -y build-essential gcc-13 python3 coreutils
mkdir /work
cp -R /src/. /work/
cd /work
make clean
make CC=gcc-13
./dma-sim -n 1 -D 0 -q 8 -p fifo -t 2 -S 0
make test CC=gcc-13
```

Use the container for walkthroughs and functional checks. Its Linux VM and host scheduling can affect timing, so collect report measurements on the Mint lab image.

## Useful runs

From the directory where you built the simulator:

```sh
./dma-sim -h
./dma-sim -c -n 8 -D 2 -q 2 -p rr -t 2 -S 0
./dma-sim -n 8 -D 2 -q 2 -p rr -t 2 -S 0
./dma-sim -C -n 1 -D 0 -t 2 -S 0 > results.csv
./dma-sim -v -n 1 -D 0 -t 2 -S 0 2> trace.log
```

The `-c` option checks settings without running. The `-S` option fixes the workload seed, while thread scheduling can still vary. CSV goes to standard output and the optional request trace goes to standard error. Enable tracing for debugging and leave it off for timing measurements.

See the [simulator README](codebase/README.md) for measurement definitions, timing checks and details of the test suite.
