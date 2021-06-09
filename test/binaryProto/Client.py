import socket
import struct

# type codes:
#
# c    1  char
# b    1  signed char
# B    1  unsigned char
# h    2  short
# H    2  unsigned short
# i,l  4  int, long
# I,L  4  unsigned int, unsigned long
# q    8  long long
# Q    8  unsigned long long
# f    4  float
# d    8  double


class BinaryProtoClient:
    def __init__(self, host: str, port: int, packet_length: int, config: list):
        """
        config: list of (name, type code) tuples
        """
        self._socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self._socket.connect((host, port))
        self._packet_length = packet_length
        self._config = config
        # assuming little endian, use ">" for big endian
        fmt_string = "<"
        for name, type in config:
            fmt_string += type
        self._decoder = struct.Struct(fmt_string)

    def parse_bytes(self, data: bytes):
        """
        Return an iterator over all variables in a package
        """
        if len(data) != self._packet_length:
            raise ValueError("Buffer size mismatch")
        if data[self._decoder.size:] != bytes(self._packet_length - self._decoder.size):
            raise ValueError("Buffer is not zero-filled")

        for (name, _), value in zip(self._config, self._decoder.iter_unpack(data[:self._decoder.size])):
            yield (name, value)

    def do_read(self):
        """
        Return an iterator over decoded packages
        """
        while True:
            data = self._socket.recv(self._packet_length)
            if len(data) == 0:
                return
            yield list(self.parse_bytes(data))


if __name__ == "__main__":
    # list of (variable name, type code)
    config = [ ("Var1", "c"), ("Var2", "d") ]
    b = BinaryProtoClient("127.0.0.1", 2010, 32, config)
    for data in b.do_read():
        print(data)
