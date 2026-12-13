"""Every tile face has the shared desktop detail (detail/rim_and_stars.svg)
as desktop_detail.py writes it: none left out or edited apart."""

import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import desktop_detail  # noqa: E402


class DesktopDetailTest(unittest.TestCase):
    def test_every_face_has_the_shared_rim_and_stars(self):
        self.assertEqual(len(desktop_detail.FACES), 19)
        self.assertEqual(desktop_detail.main(["desktop_detail.py", "--check"]), 0)

    def test_put_after_the_border_or_replaced(self):
        group = desktop_detail.shared_group()
        face = '<svg><polygon fill="#182237"/><polygon stroke="#2c3b58" stroke-width="2"/><circle/></svg>'
        once = desktop_detail.with_group(face, group)
        self.assertIn('stroke-width="2"/>' + group + "<circle/>", once)
        self.assertEqual(desktop_detail.with_group(once, group), once)
        old = once.replace(group, '<g class="desktop-detail" id="rim-and-stars"><circle/></g>')
        self.assertEqual(desktop_detail.with_group(old, group), once)


if __name__ == "__main__":
    unittest.main()
