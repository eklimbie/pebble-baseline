#
# This file is the default set of rules to compile a Pebble application.
#
# Feel free to customize this to your needs.
#
import json
import os.path
import sys

top = '.'
out = 'build'


def app_version_defines(ctx):
    # The app's version from package.json, for META (DESIGN.md §6, F-23). The SDK
    # already refuses a major or minor outside 0-255 and more than three parts, but
    # keeps only major.minor in the app (generate_appinfo.py), so the build passes
    # all three. META carries the patch as a u16.
    with open(os.path.join(ctx.path.abspath(), 'package.json'), encoding='utf-8') as f:
        version = json.load(f)['version']
    parts = (version.split('.') + ['0', '0'])[:3]
    limits = (255, 255, 65535)
    if not all(p.isascii() and p.isdigit() and int(p) <= m for p, m in zip(parts, limits)):
        ctx.fatal('package.json version {} is not MAJOR.MINOR.PATCH within 255.255.65535'
                  .format(version))
    return ['JDV_VERSION_{}={}'.format(name, int(p))
            for name, p in zip(('MAJOR', 'MINOR', 'PATCH'), parts)]


def make_plugin(ctx):
    # The phone plugin's script is two source files joined (tools/make_plugin.py)
    sys.path.insert(0, os.path.join(ctx.path.abspath(), 'tools'))
    import make_plugin as mp
    mp.make()


def options(ctx):
    ctx.load('pebble_sdk')


def configure(ctx):
    """
    This method is used to configure your build. ctx.load(`pebble_sdk`) automatically configures
    a build for each valid platform in `targetPlatforms`. Platform-specific configuration: add your
    change after calling ctx.load('pebble_sdk') and make sure to set the correct environment first.
    Universal configuration: add your change prior to calling ctx.load('pebble_sdk').
    """
    make_plugin(ctx)  # before the SDK checks that the plugin script exists
    ctx.load('pebble_sdk')


def build(ctx):
    make_plugin(ctx)
    ctx.load('pebble_sdk')

    build_worker = os.path.exists('worker_src')
    binaries = []
    version_defines = app_version_defines(ctx)

    cached_env = ctx.env
    for platform in ctx.env.TARGET_PLATFORMS:
        ctx.env = ctx.all_envs[platform]
        ctx.set_group(ctx.env.PLATFORM_NAME)
        # SDK 4.44's linker script puts code and data in one RWX segment, so every build
        # warns "LOAD segment with RWX permissions". That layout is the SDK's, and the
        # firmware loads apps that way, so the warning is silenced to keep builds at zero.
        ctx.env.append_unique('LINKFLAGS', ['-Wl,--no-warn-rwx-segments'])
        ctx.env.append_unique('DEFINES', version_defines)
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob('src/c/**/*.c'), target=app_elf, bin_type='app')

        if build_worker:
            worker_elf = '{}/pebble-worker.elf'.format(ctx.env.BUILD_DIR)
            binaries.append({'platform': platform, 'app_elf': app_elf, 'worker_elf': worker_elf})
            ctx.pbl_build(source=ctx.path.ant_glob('worker_src/c/**/*.c'),
                          target=worker_elf,
                          bin_type='worker')
        else:
            binaries.append({'platform': platform, 'app_elf': app_elf})
    ctx.env = cached_env

    ctx.set_group('bundle')
    ctx.pbl_bundle(binaries=binaries,
                   js=ctx.path.ant_glob(['src/pkjs/**/*.js',
                                         'src/pkjs/**/*.json',
                                         'src/common/**/*.js']),
                   js_entry_file='src/pkjs/index.js')
