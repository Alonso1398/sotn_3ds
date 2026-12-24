# SPDX-License-Identifier: AGPL-3.0-or-later
"""Known disc images and their identifying metadata.

A hash is not game data. These records let the builder recognise a file the
user already owns and warn about the wrong disc before anything is copied.
"""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class DiscInfo:
    key: str
    name: str
    md5: str
    size: int | None
    kind: str
    installable: bool
    note: str = ""


KNOWN_DISCS: dict[str, DiscInfo] = {
    "bb540de60ee3b245ae793847ffef39ab": DiscInfo(
        key="ultimate-v1.6",
        name="SOTN Ultimate (PS1 Version) v1.6",
        md5="bb540de60ee3b245ae793847ffef39ab",
        size=677667648,
        kind="ps1-track1",
        installable=False,
        note=(
            "Latest upstream Ultimate release, recognised but not installable "
            "yet: the current 0.0.1-beta port targets the v1.5 LBA layout. "
            "v1.6 support is in progress (spike/v1.6); use the official v1.5 "
            "builder and v1.5 Track 1 .bin for the current release."
        ),
    ),
    "901d74656aedbd8da3050d6a3716f32f": DiscInfo(
        key="ultimate-v1.4",
        name="SOTN Ultimate (PS1 Version) v1.4",
        md5="901d74656aedbd8da3050d6a3716f32f",
        size=704762688,
        kind="ps1-track1",
        installable=False,
        note=(
            "Superseded: this 0.0.1 build targets Ultimate v1.5. "
            "v1.4 has different LBAs and is rejected."
        ),
    ),
    "bff57a70f92e84b0812b57a85450c35c": DiscInfo(
        key="ultimate-v1.5",
        name="SOTN Ultimate (PS1 Version) v1.5",
        md5="bff57a70f92e84b0812b57a85450c35c",
        size=715485456,
        kind="ps1-track1",
        installable=True,
        note=(
            "Self-contained single-track Ultimate disc (XA music in Track 1). "
            "v1.5 is the layout the port targets: every LBA in include/lba_us.h "
            "moved against v1.4, LEN_BIN_RIC and the pause-menu overlay "
            "(OFF_BIN_CHARMENU, after ARC_F2.BIN) are new. A v1.4 disc is "
            "silently misread by v1.5 code - there is no version string on the "
            "disc, identification is this hash."
        ),
    ),
    "acbb3a2e4a8f865f363dc06df147afa2": DiscInfo(
        key="retail-us-track1",
        name="Castlevania: Symphony of the Night (USA) Track 1",
        md5="acbb3a2e4a8f865f363dc06df147afa2",
        size=538655040,
        kind="ps1-track1",
        installable=False,
        note=(
            "Retail US Track 1 is recognised but not installable yet: the "
            "first release targets the Ultimate disc. Track 2 is also needed "
            "for retail CD audio."
        ),
    ),
    "32f037579707e192320db6e8f24ef571": DiscInfo(
        key="saturn-jp-track1",
        name="Akumajou Dracula X: Gekka no Yasoukyoku (Saturn, Japan) Track 1",
        md5="32f037579707e192320db6e8f24ef571",
        size=None,
        kind="saturn-track1",
        installable=False,
        note="Saturn source disc. It is an input to the Ultimate builder, not a 3DS game image.",
    ),
    "9734bc89f4956324c28df897e25f1a71": DiscInfo(
        key="psp-usa-iso",
        name="Castlevania: The Dracula X Chronicles (PSP, USA)",
        md5="9734bc89f4956324c28df897e25f1a71",
        size=None,
        kind="psp-iso",
        installable=False,
        note="PSP source disc. It is an input to the Ultimate builder, not a 3DS game image.",
    ),
}


def lookup(md5: str) -> DiscInfo | None:
    return KNOWN_DISCS.get(md5.lower())
