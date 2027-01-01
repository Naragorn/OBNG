from struct import pack_into
import unittest

from survey_materials import descriptor, mip_tags, blocks


def fixture():
    data = bytearray(128)
    data[:4] = b'DDS '
    data[84:88] = b'DXT3'
    pack_into('<5I',data,12,256,512,0,0,9)
    for i in range(9):
        data += bytes(max(1,128>>i)*max(1,64>>i)*16)
    return data


class Materials(unittest.TestCase):
    def test_chain(self):
        data = fixture()
        tags = mip_tags(data)
        self.assertEqual(tags[0],blocks(bytearray(512*256),2048))
        self.assertEqual(tags[2],blocks(bytearray(16),16))
        self.assertEqual(tags[3],0)
        data[-1]=1
        self.assertEqual(tags[:2],mip_tags(data)[:2])
        self.assertNotEqual(tags[2],mip_tags(data)[2])
        pack_into('<I',data,28,10)
        data.extend(bytes(16))
        self.assertEqual(mip_tags(data)[3],tags[2])

    def test_reject(self):
        data = fixture()
        for bad in (data[:120],data[:-1],data+b'1',b'nope'+data[4:],data[:84]+b'DXT5'+data[88:]):
            with self.assertRaises(ValueError):
                mip_tags(bad)
        self.assertIsNone(descriptor(data[:100]))
