# Third-party components

## JUCE 9.0.6

The native wrapper and editor use JUCE, copyright Raw Material Software Limited.

- Source: https://github.com/juce-framework/JUCE
- Release: https://github.com/juce-framework/JUCE/releases/tag/9.0.6
- Pinned commit: `654bdbc7a9db0dae90849b44abe91f339e9f0768`
- Archive SHA-256: `152ac7a137bf738454ee49309ae969d0ae3abdeef7ebf1fb0c479c1f9ccc39b9`

JUCE framework modules are dual licensed under AGPLv3 and the JUCE EULA. For
the public **Amp Playground 0.1.0-alpha.1** binaries, the project owner selected
the **JUCE 9 Starter** licence. This is the distribution basis for this alpha;
the original Amp Playground source has not been relicensed under AGPLv3.

Starter is the free perpetual tier in the JUCE 9 EULA. Its individual revenue
or funding criteria and distribution terms remain those in sections 1.2.1
and 1.9 of that agreement. Developers who modify or distribute a new build
must establish their own applicable JUCE licensing basis. This notice does
not relicense JUCE or grant a separate JUCE framework licence.

The exact upstream `LICENSE.md`, including its bundled dependency notices, is
included under `Licenses/JUCE-LICENSE.md` in binary packages. The JUCE source is
fetched into the build/dependency directory; it is not vendored into this repo.

License references:

- https://github.com/juce-framework/JUCE/blob/9.0.6/LICENSE.md
- https://juce.com/legal/juce-9-licence/
- https://www.gnu.org/licenses/agpl-3.0.html

Permission to use the original Amp Playground alpha binaries is stated in
`LICENSE_ALPHA.md`. Third-party rights and notices remain separate.

## Steinberg VST3 SDK

The VST3 wrapper uses the SDK bundled with the pinned JUCE source. The current
SDK is MIT licensed; its copyright and permission notice remain in the source
and are included in the package when present in the bundled SDK.

- https://github.com/steinbergmedia/vst3sdk
- https://steinbergmedia.github.io/vst3_dev_portal/

## Validation tooling

CI may download Tracktion pluginval v1.0.4 to validate VST3 bundles. pluginval is
GPLv3 software and is a separate testing tool; it is not linked into or included
in the Amp Playground products.

- https://github.com/Tracktion/pluginval/releases/tag/v1.0.4
- https://github.com/Tracktion/pluginval/blob/v1.0.4/LICENSE

## Sound references

Factory sounds and DSP here are an original native implementation based on the
Amp Playground code and its parameter schema. No GS-5 binary, preset data,
impulse response, branding, or proprietary algorithm is included. The Deep
direction is a sound-design reference, not a claim of equivalence.
