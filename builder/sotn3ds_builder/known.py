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
    "901d74656aedbd8da3050d6a3716f32f": DiscInfo(
        key="ultimate-v1.4",
        name="SOTN Ultimate (PS1 Version) v1.4",
        md5="901d74656aedbd8da3050d6a3716f32f",
        size=704762688,
        kind="ps1-track1",
        installable=True,
        note="Self-contained single-track Ultimate disc (XA music in Track 1).",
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
