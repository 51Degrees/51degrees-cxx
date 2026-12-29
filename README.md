# 51Degrees Device Detection and IP Intelligence for C and C++

<img src=".github/images/logo.png" alt="51Degrees" title="Data rewards the curious" width="160">

**C and C++ libraries for Device Detection and IP Intelligence**

Our User-Agent parser for C and C++ supports Device Detection, browser detection, mobile detection, and crawler detection on-premise. IP Intelligence adds IP geolocation, including IP to country data.

An alternative to MaxMind, IP2Location, IPinfo, DB-IP and Digital Element.

It reads User-Agent and User-Agent Client Hints, HTTP request headers that carry browser and device information.

## Install

Clone with the submodules, then follow the build instructions below.

```
git clone --recurse-submodules https://github.com/51Degrees/51degrees-cxx.git
```

Try the [User-Agent tester](https://51degrees.com/developers/user-agent-tester?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=install) and [IP tester](https://51degrees.com/developers/ip-tester?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=install).

Created from `common-cxx`, `device-detection-cxx`, `ip-intelligence-cxx`, and `ip-graph-cxx`, this repository continues their work.

### Build

Once the build tools and data files described below are in place, build everything from the repository root:

```
mkdir build
cd build
cmake ..
cmake --build . --config Release
```

| Product | Read first | Documentation |
| --- | --- | --- |
| Device Detection | [docs/dd/README.md](docs/dd/README.md) | [Guide](https://51degrees.com/documentation/_device_detection__quickstart.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=device-detection-guide), [C](https://51degrees.com/documentation/apis/device-detection-cxx/group___fifty_one_degrees_device_detection.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=device-detection-c) and [C++](https://51degrees.com/documentation/apis/device-detection-cxx/namespaces.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=device-detection-cpp) |
| IP Intelligence | [docs/ipi/README.md](docs/ipi/README.md) | [Guide](https://51degrees.com/documentation/_ip_intelligence__quickstart.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=ip-intelligence-guide), [C](https://51degrees.com/documentation/apis/ip-intelligence-cxx/group___fifty_one_degrees_ip_intelligence_api.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=ip-intelligence-c) and [C++](https://51degrees.com/documentation/apis/ip-intelligence-cxx/namespaces.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=ip-intelligence-cpp) |
| Common library | [src/common/README.md](src/common/README.md) | [C](https://51degrees.com/documentation/apis/device-detection-cxx/group___fifty_one_degrees_common.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=common-c) |

## What is where

| Path | Contents |
| --- | --- |
| `src/common` | The common library both products are built on |
| `src/dd` | Device Detection, with the Hash algorithm in `src/dd/hash` |
| `src/ipi` | IP Intelligence, with the IP graph in `src/ipi/graph` |
| `test/common`, `test/dd`, `test/ipi` | Unit, integration and performance tests |
| `examples/dd`, `examples/ipi` | C and C++ examples |
| `docs/dd`, `docs/ipi` | Doxygen configuration for the reference documentation |
| `tools/dd` | Command line tools, such as `js-snippet-export`, which exports the JavaScript snippets in a data file |
| `VisualStudio` | Visual Studio solutions for each product |
| `data` | The [data](https://github.com/51Degrees/data) submodule, whose `device-detection` and `ip-intelligence` folders hold the data files the tests and examples use |
| `ci` | The scripts the shared 51Degrees CI workflows call |

## Getting the code and data

Clone with the submodules:

```
git clone --recurse-submodules https://github.com/51Degrees/51degrees-cxx.git
```

If you have already cloned the repository, fetch them with:

```
git submodule update --init
```

The data files themselves are not stored in a repository. The `data` submodule
holds a `.link` file for each free one, where the file goes, and two scripts
that download them. From the repository root, run

```
sh data/get-data-files.sh
```

or, in PowerShell,

```
./data/get-data-files.ps1
```

They download the Device Detection Lite file, the 20,000 User-Agents and
evidence records, and the IP Intelligence Lite and ASN files. A file that is
already there is kept, unless `-u` (`-Update`) asks for a newer one or `-f`
(`-Force`) downloads it again. An example whose file is missing runs the script
for that file itself.

The tests and examples find the data files by searching upward from where they
run for the folder `data/device-detection` or `data/ip-intelligence`.

A zip download of this repository does not contain the submodules, so the data
repository has to be downloaded separately.

## Build tools

On Windows you need Visual Studio 2019 or later, or the
[C++ Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/),
with Platform Toolset `v142` and Windows SDK `10.0.18362.0` or later.

On Linux and macOS you need [CMake 3.24](https://cmake.org/) or later and a
compiler that supports C11 and C++17. Linux builds link `libatomic`, which GCC
5 and later include.

## Building with CMake

From the repository root:

```
mkdir build
cd build
cmake ..
cmake --build . --config Release
```

On x64 Windows add `-A x64` to the `cmake ..` command, as CMake builds for
Win32 by default. Libraries go to `build/lib` and executables, examples and
tests included, go to `build/bin`.

These options choose what is built:

| Option | Default | Effect |
| --- | --- | --- |
| `_51DEGREES_BUILD_DEVICE_DETECTION` | `ON` | Device Detection libraries, examples and tests |
| `_51DEGREES_BUILD_IP_INTELLIGENCE` | `ON` | IP Intelligence libraries, examples and tests |
| `BUILD_TESTING` | `ON` | All tests. Turn it off when cross compiling, for example arm64 on an x64 Mac, as the tests cannot run |
| `_51DEGREES_COMMON_CXX_BUILD_TESTING` | `ON` | The common library's own tests |
| `_51DEGREES_BUILD_EXAMPLES` | `ON` | The examples and the `js-snippet-export` tool. The tests use them, so they are built whenever `BUILD_TESTING` is on |
| `_51DEGREES_INSTALL` | `ON` when this repository is the top level build | The install rules described in [Installing](#installing) |
| `_51DEGREES_VERSION` | The nearest version tag in a Git clone, otherwise `0.0.0` | The version the installed package reports |
| `_51DEGREES_WARNINGS_AS_ERRORS` | `ON` when the environment variable of the same name is `true`, in any case, otherwise `OFF` | Makes compiler warnings errors. 51Degrees' own builds turn it on. Leave it off to build with a compiler newer than the one CI uses, which shows a new warning without stopping the build |

[`docs/names.md`](docs/names.md) lists every CMake option, environment
variable and secret this repository reads or defines.

The compile options of the common library, `_51DEGREES_MEMORY_ONLY`,
`_51DEGREES_NO_THREADING` and `_51DEGREES_EXCEPTIONS_DISABLED`, apply to the
whole build and are described in the
[common library README](src/common/README.md#build-options). IP Intelligence
always builds its own copy of common with large data file support and the
reduced file layout, so its libraries link `fiftyone-common-c-ipi` and
`fiftyone-common-cxx-ipi`.

When this repository is the top level build, that copy also has its own linked
C names, so one C program can link both products, and
[`test/both`](test/both) is the smallest example. A project that includes this
CMake file keeps the original names unless it sets
`-D_51DEGREES_IPI_SYMBOLS=ON`.

Another CMake project can build these libraries as part of its own build by
including this repository's `CMakeLists.txt`, with the options above set
first.

### Installing

`cmake --install` installs the libraries of each product built, their headers
and a CMake package. With the tests and examples off, the build needs neither
the data files nor the network, so a source archive without the submodules is
enough. A source archive has no Git history, so give it the version.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -D_51DEGREES_BUILD_EXAMPLES=OFF -D_51DEGREES_VERSION=<version>
cmake --build build --config Release
cmake --install build --config Release --prefix <install folder>
```

Another CMake project then finds the package and links the library it uses,
which brings the libraries that one needs.

```
find_package(51Degrees CONFIG REQUIRED)
target_link_libraries(app PRIVATE 51Degrees::hash-cxx)
```

| Product | C | C++ |
| --- | --- | --- |
| Device Detection | `51Degrees::hash-c` | `51Degrees::hash-cxx` |
| IP Intelligence | `51Degrees::ip-intelligence-c` | `51Degrees::ip-intelligence-cxx` |

The headers are installed under `include/51degrees` with the layout of `src`,
so a program includes, for example, `<51degrees/dd/hash/hash.h>` or
`<51degrees/ipi/EngineIpi.hpp>`. The IP Intelligence targets carry the
definitions their copy of common is compiled with. A program that uses both
products in C++ needs libraries built with `-D_51DEGREES_CXX_BOTH_PRODUCTS=ON`.
[`test/install`](test/install) is a small project that builds against an
install, and `ci/check-install.ps1` runs it in CI.
[`test/install/examples`](test/install/examples) builds the examples against
an install in the same way.

## Building with Visual Studio

CMake in an MSVC environment produces a Visual Studio solution, `51Degrees`,
with every library, example and test. There are also dedicated solutions:

- `VisualStudio/Common/FiftyOne.Common.sln`
- `VisualStudio/DeviceDetection/DeviceDetection.sln`
- `VisualStudio/IpIntelligence/IpIntelligence.sln`

Besides `Debug` and `Release` they have `MemoryOnly` configurations, which hold
the data in continuous memory for performance, and `Single`
configurations, which do not support multi threaded use.

## Tests

The tests use the [Google Test framework](https://github.com/google/googletest),
which CMake downloads. Download the data files first, as described above,
because many tests fail or are skipped without them. Run every test from the
build folder with:

```
ctest -C Release
```

Keep the data files on a local disk. Some tests make millions of small reads,
so from a network share the suite can take hours, and single tests can reach the
1,500 second limit ctest gives each test. The `BalancedTemp` tests can each copy
the data file to the build folder, so keep that on a local disk too, and with a
large data file run fewer of them at once.

Each product's tests carry a label, so `ctest -C Release -L dd` runs only the
Device Detection tests, and `-L ipi` and `-L common` the others. The common
tests run twice, once against each copy of the common library, and the second
run's names start `Ipi.`.

The Visual Studio solutions get Google Test from NuGet. For the tests to appear
in the Test Explorer, install the
[Test Adapter for Google Test](https://marketplace.visualstudio.com/items?itemName=VisualCPPTeam.TestAdapterforGoogleTest).

### Code coverage

A `Debug` build with gcc or clang adds copies of the libraries ending `-cov`
that are built for coverage, and links the tests to them. On Linux and macOS, a
build with `_51DEGREES_WITH_ASAN` leaves them out. After running the
tests, install [gcovr](https://gcovr.com/) 7.2 or later (`pip3 install gcovr`)
and generate a report from the build folder:

```
mkdir -p coverage; gcovr -r .. --html-details -o coverage/coverage.html
```

## Making changes

Every 51Degrees API for another language includes this repository as a
submodule, and its nightly build moves that submodule to the newest commit on
`main`, whether tagged or not. A commit on `main` therefore starts a new release
of every language's packages the next night.

So small changes merge into `rc` rather than `main`. Pull requests target `rc`,
and when a release is wanted one pull request merges `rc` into `main`, so the
languages update once for all of them.

- The nightly build and the Pull Requests workflow build each pull request into
  `rc` on the configurations its changes need, which
  [`ci/select-options.ps1`](ci/select-options.ps1) chooses, and merge one that
  passes when it is not a draft and has no review requested, so a pull request
  stays a draft until it has been reviewed. A change to documentation alone
  builds nothing. To build a draft, use common-ci's
  [`nightly-pull-request.yml`](https://github.com/51Degrees/common-ci/blob/main/.github/workflows/nightly-pull-request.yml)
  started with `dryrun: 'true'` and `branch: rc`. It builds the entries
  `ci/select-options.ps1` chooses unless `full-matrix` is `true`, which
  builds every entry, macOS included.
- The release pull request from `rc` into `main` is built on every
  configuration by
  [`release-pull-request.yml`](.github/workflows/release-pull-request.yml).
  Wait for it to pass before merging.
- Data file updates still reach `main` every night. Merge `main` into
  `rc` before opening the release pull request.
- GitHub closes an issue only when its fix reaches `main`, so the release pull
  request names every issue its changes fix.

## History

| Earlier repository | What it held |
| --- | --- |
| [common-cxx](https://github.com/51Degrees/common-cxx) | Shared C code |
| [device-detection-cxx](https://github.com/51Degrees/device-detection-cxx) | Device Detection in C and C++ |
| [ip-intelligence-cxx](https://github.com/51Degrees/ip-intelligence-cxx) | IP Intelligence in C and C++ |
| [ip-graph-cxx](https://github.com/51Degrees/ip-graph-cxx) | The IP graph data structure |


This repository brings together `common-cxx`, `device-detection-cxx`,
`ip-intelligence-cxx` and `ip-graph-cxx`. Their full history is included, with
every commit keeping its original SHA, so `git log --follow` traces a file
back through its move into this layout. The tags and releases of the original
repositories stay with those repositories.
[docs/path-map.md](docs/path-map.md) lists where each of their paths is now.

## License

[European Union Public Licence v1.2](LICENSE), with the two additional terms
stated in the header of every source file.

## Find out more

- [Device Detection](https://51degrees.com/device-detection?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=find-out-more)
- [IP Intelligence](https://51degrees.com/ip-intelligence?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=find-out-more)
- [Documentation](https://51degrees.com/documentation/index.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-cxx&utm_content=readme.md&utm_term=find-out-more)
- https://github.com/51Degrees/51degrees-cxx
