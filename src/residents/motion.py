# SPDX-License-Identifier: Apache-2.0
"""Read and edit MirrorLife RLC1 rigid-part motion with the standard library.

Positions are centimetres in a left-handed Z-up world. Rotations are XYZW
quaternions. Parts have world transforms, so no parent multiplication is needed.
"""

from __future__ import annotations

import csv
import math
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, NamedTuple

_HEADER = struct.Struct("<4sIII")
_POSE = struct.Struct("<7f")
_LIMIT = 128 * 1024 * 1024
_FIELDS = ("frame", "slot", "x_cm", "y_cm", "z_cm", "qx", "qy", "qz", "qw")


class ResidentError(ValueError):
    """An input diagnostic that omits filenames, raw values and user-defined labels."""


class Pose(NamedTuple):
    x: float
    y: float
    z: float
    qx: float
    qy: float
    qz: float
    qw: float

    def gltf(self) -> tuple[tuple[float, ...], tuple[float, ...]]:
        """Return translation in metres and unit rotation in the scene's Y-up basis."""
        q = _unit((-self.qx, -self.qz, -self.qy, self.qw))
        return (self.x / 100, self.z / 100, self.y / 100), q


def _unit(q: tuple[float, ...]) -> tuple[float, ...]:
    scale = math.hypot(*q)
    if not (0.999 <= scale <= 1.001):
        raise ResidentError("expected an XYZW unit quaternion")
    return tuple(v / scale for v in q)


def _interpolate(a: Pose, b: Pose, weight: float) -> Pose:
    qa, qb = _unit(a[3:]), _unit(b[3:])
    dot = sum(x * y for x, y in zip(qa, qb))
    if dot < 0:
        qb = tuple(-v for v in qb)
        dot = -dot
    if dot > 0.9995:
        left, right = 1 - weight, weight
    else:
        theta = math.acos(dot)
        left = math.sin((1 - weight) * theta) / math.sin(theta)
        right = math.sin(weight * theta) / math.sin(theta)
    q = _unit(tuple(left * x + right * y for x, y in zip(qa, qb)))
    xyz = (x + (y - x) * weight for x, y in zip(a[:3], b[:3]))
    return Pose(*xyz, *q)


@dataclass(frozen=True)
class Clip:
    """Packed motion with zero-based indexing and an immutable byte payload."""

    parts: int
    frames: int
    hz: int
    _body: bytes

    def __post_init__(self) -> None:
        if any(type(n) is not int for n in (self.parts, self.frames, self.hz)):
            raise ResidentError("RLC1 counts must be integers")
        if not (0 < self.parts <= 1024 and 0 < self.hz <= 1000 and self.frames > 0):
            raise ResidentError("invalid part count, sample rate or frame count")
        length = self.parts * self.frames * _POSE.size
        if not isinstance(self._body, bytes) or length > _LIMIT or length != len(self._body):
            raise ResidentError("unexpected RLC1 payload length")
        for index, pose in enumerate(_POSE.iter_unpack(self._body)):
            if not all(math.isfinite(x) for x in pose) or abs(math.hypot(*pose[3:]) - 1) > 0.001:
                frame, slot = divmod(index, self.parts)
                raise ResidentError(f"invalid transform at frame {frame}, slot {slot}")

    @classmethod
    def read(cls, path: Path | str) -> Clip:
        with Path(path).open("rb") as source:
            header = source.read(_HEADER.size)
            if len(header) != _HEADER.size:
                raise ResidentError("truncated RLC1 header")
            magic, parts, frames, hz = _HEADER.unpack(header)
            if magic != b"RLC1":
                raise ResidentError("expected the RLC1 file signature")
            size = parts * frames * _POSE.size
            if size > _LIMIT:
                raise ResidentError("motion exceeds the reader's 128 MiB limit")
            # Reading one extra byte rejects trailing frames and mixed clips.
            return cls(parts, frames, hz, source.read(size + 1))

    @classmethod
    def from_frames(cls, rows: Iterable[Iterable[Pose]], hz: int) -> Clip:
        parts, count = 0, 0
        data = bytearray()
        for frame in rows:
            poses = tuple(frame)
            if not count:
                parts = len(poses)
            if not parts or len(poses) != parts:
                raise ResidentError(f"inconsistent slot count at frame {count}")
            if len(data) + parts * _POSE.size > _LIMIT:
                raise ResidentError("motion exceeds the reader's 128 MiB limit")
            for pose in poses:
                data.extend(_POSE.pack(*pose))
            count += 1
        return cls(parts, count, hz, bytes(data))

    @property
    def last_time(self) -> float:
        """Timestamp of the last stored frame, in seconds."""
        return (self.frames - 1) / self.hz

    @property
    def period(self) -> float:
        """One loop, including the final interval back to the first frame."""
        return self.frames / self.hz

    def at(self, frame: int, slot: int) -> Pose:
        if not (0 <= frame < self.frames and 0 <= slot < self.parts):
            raise IndexError("frame or slot outside the clip")
        start = (frame * self.parts + slot) * _POSE.size
        return Pose(*_POSE.unpack_from(self._body, start))

    def frame(self, frame: int) -> tuple[Pose, ...]:
        return tuple(self.at(frame, slot) for slot in range(self.parts))

    def sample(self, seconds: float, *, loop: bool = False) -> tuple[Pose, ...]:
        """Lerp positions and slerp rotations. Clamp at both ends unless looping."""
        if not math.isfinite(seconds):
            raise ResidentError("expected a finite playback time")
        t = seconds % self.period if loop else min(max(seconds, 0.0), self.last_time)
        u = t * self.hz
        i = min(math.floor(u), self.frames - 1)
        j = (i + 1) % self.frames if loop else min(i + 1, self.frames - 1)
        return tuple(_interpolate(self.at(i, k), self.at(j, k), u - i) for k in range(self.parts))

    def write(self, path: Path | str) -> None:
        with Path(path).open("wb") as out:
            out.write(_HEADER.pack(b"RLC1", self.parts, self.frames, self.hz))
            out.write(self._body)

    def to_csv(self, path: Path | str) -> None:
        """Write editable transforms in frame-major order. Sample rate stays external."""
        with Path(path).open("w", encoding="utf-8", newline="") as out:
            writer = csv.writer(out)
            writer.writerow(_FIELDS)
            for index, pose in enumerate(_POSE.iter_unpack(self._body)):
                writer.writerow((*divmod(index, self.parts), *(format(v, ".9g") for v in pose)))

    @classmethod
    def from_csv(cls, path: Path | str, *, parts: int, hz: int) -> Clip:
        if parts <= 0:
            raise ResidentError("expected a positive slot count")
        data = bytearray()
        with Path(path).open(encoding="utf-8-sig", newline="") as source:
            rows = csv.reader(source)
            if tuple(next(rows, [])) != _FIELDS:
                raise ResidentError("unexpected motion CSV header")
            for index, row in enumerate(rows):
                if len(row) != len(_FIELDS):
                    raise ResidentError(f"expected {len(_FIELDS)} fields at CSV line {rows.line_num}")
                try:
                    position = int(row[0]), int(row[1])
                except ValueError:
                    raise ResidentError(f"invalid frame or slot at CSV line {rows.line_num}") from None
                if position != divmod(index, parts):
                    raise ResidentError(f"unexpected frame or slot at CSV line {rows.line_num}")
                if len(data) + _POSE.size > _LIMIT:
                    raise ResidentError("motion exceeds the reader's 128 MiB limit")
                # float() quotes the input by default. Report only the column and line.
                values = []
                for column in range(2, len(_FIELDS)):
                    try:
                        values.append(float(row[column]))
                    except ValueError:
                        raise ResidentError(f"invalid {_FIELDS[column]} at CSV line {rows.line_num}") from None
                try:
                    data.extend(_POSE.pack(*values))
                except OverflowError:
                    raise ResidentError(f"transform out of range at CSV line {rows.line_num}") from None
        if len(data) % (parts * _POSE.size):
            raise ResidentError("incomplete final CSV frame")
        return cls(parts, len(data) // (parts * _POSE.size), hz, bytes(data))
