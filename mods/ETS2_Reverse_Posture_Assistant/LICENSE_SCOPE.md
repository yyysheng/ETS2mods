# 许可范围 / Licensing scope

**倒车姿态助手 v1.62.4.2** 采用分项许可。玩家可免费使用、审查、自行编译和自用修改，也可以制作视频或直播。请分享官方链接。除已有授权或法律允许的情形外，向他人分发 B1 受限部分、修改版或含有这些部分的整合包，需要另行获得作者书面许可。详见 [许可索引](LICENSE) 和 [B1 中英文条款](licenses/Source-Available-B1.txt)。

The [license index](LICENSE) sets out the terms for this release. Contact [yyysheng (幽笙) via GitHub Issues](https://github.com/yyysheng/ETS2mods/issues) for permission requests.

| Material | Terms |
|---|---|
| Newly authored runtime and installer portions listed in [the scope schedule](LICENSE_SCOPE.json), including corresponding compiled portions | [Source-available B1](licenses/Source-Available-B1.txt) |
| Author's own code outside that schedule, including build tools, tests and kinematics, and new user and build documentation | [MIT](licenses/MIT-Project.txt) |
| Code previously granted under MIT | [Historical MIT](licenses/LICENSE.historical-MIT.txt) and [release history](LICENSE_HISTORY.md) |
| Third-party components | [Third-party notices](THIRD_PARTY_NOTICES.md) and accompanying licenses |
| Models, textures, icons, definitions and other assets | Outside the new code licenses. No new grant or claim of ownership. |

The line ranges in LICENSE_SCOPE.json are upper bounds against v1.62.3.3. Prior code, moved or reused portions, third-party rights, facts and independent implementations remain outside B1. Platform permissions and statutory rights are preserved. A copy of the notices inside the Workshop resources does not place the resources under B1.

## Build and integrity

The release tag is [reverse-posture-assistant-v1.62.4.2](https://github.com/yyysheng/ETS2mods/tree/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant). [LICENSE_PACKAGE.json](LICENSE_PACKAGE.json) specifies the notices and digests checked during packaging. The public project contains the inputs needed to build and package this version. See [BUILDING.md](BUILDING.md).

Decode strict UTF-8, replace only CRLF pairs with LF, encode as UTF-8 and compute SHA-256. Preserve the BOM if present, lone CR, whitespace and final newline. This rule applies to historical_mit_sha256_lf, notice_sha256_lf and the schedule's sha256_lf fields. The original historical LICENSE blobs in the table have LF endings. Installation and download hashes cover the actual file bytes without normalization.
