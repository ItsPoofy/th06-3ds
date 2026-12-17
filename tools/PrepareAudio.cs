using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Threading.Tasks;
using System.Collections.Generic;
using VGAudio.Codecs.GcAdpcm;

class PrepareAudio
{
    const int BlockFrames = 14336;

    // Highest whole-percent gain that passes DecodeBlock on the entire soundtrack.
    const int SoundtrackGain = 92;
    static readonly Dictionary<string, int> LoopStartByPcmHash = new Dictionary<string, int>
    {
        { "1E65CE86A6A9451A2EFDF27B1C5ECFE4331C6512A9DC0A583BD0BC0678F1EE66", 264615 }, // th06_01
        { "F41715997657E9DEFD65FD533535B85EAC90E5994A73C9831A64970CCF2DC901", 915840 }, // th06_02
        { "EB76B08DC43DAAD1C2ABB2577930BF28BFD2EF7C579C2E63E6580751FBC13AE2", 126772 }, // th06_03
        { "A19C4A1921F284BE8A90FEE12A12907ACA1582E010348CC336C41562408756EA", 303922 }, // th06_04
        { "510E0F4638FBA978A2BAF7C43D2D3DA6C1846B29F921F46A529EF8029ADED825", 255387 }, // th06_05
        { "7E078DEAD8BC9DEE5450C6515510F4D8CD0CDDDED335BCE495CC70CEE4243C37", 1984125 }, // th06_06
        { "6A5290169CD46EFC0BA14306F0D34C8774941858170497D2C6ED3A16D6795DBA", 1038039 }, // th06_07
        { "583D537AEB96363BDAAB7A5264071B8B3CA7273561EB82FFB8CFC49EB950E453", 182801 }, // th06_08
        { "2ABB165D92D6317A3E82295985E3C882C03DD54B11ABF4FFA3BC021DED6DFAEB", 1296010 }, // th06_09
        { "132BEBF9CA4CF857E07E1F8E54E1C16A6A5560505F0CA07137CB26D4C86EEE29", 905130 }, // th06_10
        { "34C71917BF718432884AA5AFA3CA822011DEBF40869064C38C9B566A6A3AE6D4", 239441 }, // th06_11
        { "1211D976B60526EF574D70F9A853A9203EAA60E6D11532D25CE8E28FC275812C", 165995 }, // th06_12
        { "E16E8AF9F033B876BFACA849AE39B50B1DF8E00D0CA7F435976900A633587AD3", 1464168 }, // th06_13
        { "CD085F0A65451CD051EB8BD6FB1B4EE31176271C86AB593AAA2FF3124A21CBD6", 1581217 }, // th06_14
        { "17FC61B22E92BDADD4F7019C718D13C421CEA3295C9A40AD0DA5C29133688475", 197127 }, // th06_15
        { "92F19D98E334E84D221A64CD39849A6AAC6F69DF13CE902A494E0FA9402EE213", 400219 }, // th06_16
        { "0B8BF70CFA96FD21C11ADB402992A117A29EC4105CFD43FF7C1EC3B87C6D7C96", 239507 }, // th06_17
    };

    static int InitialGain(byte[] pcm, int loopStart)
    {
        using (var sha = new SHA256CryptoServiceProvider())
        {
            string hash = BitConverter.ToString(sha.ComputeHash(pcm)).Replace("-", "");
            int knownLoop;
            return LoopStartByPcmHash.TryGetValue(hash, out knownLoop) && knownLoop == loopStart
                ? SoundtrackGain : 100;
        }
    }

    class Block
    {
        public int frames;
        public short[] previous = new short[2];
        public short[] older = new short[2];
        public byte[][] channels = new byte[2][];
    }

    static short[][] ReadTrack(string path, int frames, int loopStart, out int rate, out int percent)
    {
        using (var reader = new BinaryReader(File.OpenRead(path)))
        {
            if (reader.ReadUInt32() != 0x46464952)
                throw new InvalidDataException(path);
            reader.ReadUInt32();
            if (reader.ReadUInt32() != 0x45564157)
                throw new InvalidDataException(path);
            rate = 0;
            while (reader.BaseStream.Position + 8 <= reader.BaseStream.Length)
            {
                string id = new string(reader.ReadChars(4));
                uint size = reader.ReadUInt32();
                long end = reader.BaseStream.Position + size + (size & 1);
                if (id == "fmt " && size >= 16)
                {
                    if (reader.ReadUInt16() != 1 || reader.ReadUInt16() != 2)
                        throw new InvalidDataException("Expected stereo PCM");
                    rate = reader.ReadInt32();
                    reader.ReadUInt32();
                    if (reader.ReadUInt16() != 4 || reader.ReadUInt16() != 16)
                        throw new InvalidDataException("Expected PCM16");
                }
                if (id == "data" && rate > 0 && frames <= size / 4)
                {
                    byte[] raw = reader.ReadBytes(checked(frames * 4));
                    if (raw.Length != frames * 4)
                        throw new EndOfStreamException(path);
                    percent = InitialGain(raw, loopStart);
                    var samples = new short[][] { new short[frames], new short[frames] };
                    for (int i = 0; i < frames; i++)
                    {
                        samples[0][i] = BitConverter.ToInt16(raw, i * 4);
                        samples[1][i] = BitConverter.ToInt16(raw, i * 4 + 2);
                    }
                    return samples;
                }
                reader.BaseStream.Position = end;
            }
            throw new InvalidDataException("Missing or incomplete PCM data in " + path);
        }
    }

    // Check the reconstructed samples before saturation and carry the exact
    // predictor history into the next block, including the loop boundary.
    static bool DecodeBlock(byte[] data, int frames, short[] coefficients,
                            ref short previous, ref short older)
    {
        for (int i = 0; i < frames; i++)
        {
            int frame = i / 14 * 8;
            int header = data[frame];
            int predictor = (header >> 4) * 2;
            int packed = data[frame + 1 + i % 14 / 2];
            int value = (i & 1) == 0 ? packed >> 4 : packed & 15;
            if (value >= 8)
                value -= 16;
            int prediction = coefficients[predictor] * previous + coefficients[predictor + 1] * older;
            int sample = (value << (header & 15)) + ((prediction + 1024) >> 11);
            if (sample <= short.MinValue || sample >= short.MaxValue)
                return false;
            older = previous;
            previous = (short)sample;
        }
        return true;
    }

    static bool Encode(short[][] pcm, short[][] coefficients, int loopStart, int percent,
                       List<Block> blocks)
    {
        blocks.Clear();
        var previous = new short[2];
        var older = new short[2];
        int total = pcm[0].Length;
        for (int start = 0; start < total;)
        {
            int end = start < loopStart ? loopStart : total;
            int frames = Math.Min(BlockFrames, end - start);
            var block = new Block { frames = frames };
            for (int c = 0; c < 2; c++)
            {
                block.previous[c] = previous[c];
                block.older[c] = older[c];
                var samples = new short[frames];
                for (int i = 0; i < frames; i++)
                {
                    int scaled = pcm[c][start + i] * percent;
                    samples[i] = (short)((scaled + (scaled < 0 ? -50 : 50)) / 100);
                }
                var state = new GcAdpcmParameters { History1 = previous[c], History2 = older[c] };
                byte[] data = GcAdpcmEncoder.Encode(samples, coefficients[c], state);
                Array.Resize(ref data, (frames + 13) / 14 * 8);
                if (!DecodeBlock(data, frames, coefficients[c], ref previous[c], ref older[c]))
                    return false;
                block.channels[c] = data;
            }
            blocks.Add(block);
            start += frames;
        }
        return true;
    }

    static void WriteTrack(string path, int rate, int loopStart, int total,
                           short[][] coefficients, List<Block> blocks)
    {
        using (var writer = new BinaryWriter(File.Create(path)))
        {
            writer.Write(0x5053444e);
            writer.Write(1);
            writer.Write(rate);
            writer.Write(2);
            writer.Write(blocks.Count);
            writer.Write((loopStart + BlockFrames - 1) / BlockFrames);
            writer.Write(total);
            foreach (var channel in coefficients)
                foreach (short coefficient in channel)
                    writer.Write(coefficient);

            int offset = 92 + 24 * blocks.Count;
            foreach (var block in blocks)
            {
                int bytes = block.channels[0].Length;
                writer.Write(block.frames);
                writer.Write(bytes);
                writer.Write(offset);
                for (int c = 0; c < 2; c++)
                {
                    writer.Write((ushort)block.channels[c][0]);
                    writer.Write(block.previous[c]);
                    writer.Write(block.older[c]);
                }
                offset += bytes * 2;
            }
            foreach (var block in blocks)
                foreach (var channel in block.channels)
                    writer.Write(channel);
        }
    }

    static void EncodeTrack(string path, string positions, string output)
    {
        string name = Path.GetFileNameWithoutExtension(path);
        string pos = Path.Combine(positions, name + ".pos");
        if (!File.Exists(pos))
            return;
        int loopStart, total, rate;
        using (var reader = new BinaryReader(File.OpenRead(pos)))
        {
            loopStart = reader.ReadInt32();
            total = reader.ReadInt32();
        }
        if (loopStart < 0 || loopStart >= total)
            throw new InvalidDataException("Invalid loop points for " + name);
        int percent;
        var pcm = ReadTrack(path, total, loopStart, out rate, out percent);
        var coefficients = new short[2][];
        for (int c = 0; c < 2; c++)
            coefficients[c] = GcAdpcmCoefficients.CalculateCoefficients(pcm[c]);

        // Retry the whole track at one stereo gain to avoid audible level changes.
        var blocks = new List<Block>();
        while (!Encode(pcm, coefficients, loopStart, percent, blocks))
        {
            percent -= 4;
            if (percent < 60)
                throw new InvalidDataException("Could not encode without clipping: " + name);
        }
        WriteTrack(Path.Combine(output, name + ".ndsp"), rate, loopStart, total, coefficients, blocks);
        Console.WriteLine("{0} {1}% {2} frames", name, percent, total);
    }

    static void Main(string[] args)
    {
        Directory.CreateDirectory(args[2]);
        // Each worker holds a full stereo track and the predictor analysis buffers.
        var options = new ParallelOptions {
            MaxDegreeOfParallelism = Math.Min(Environment.ProcessorCount, Environment.Is64BitProcess ? 8 : 2)
        };
        var tracks = Directory.GetFiles(args[0], "*.wav").OrderByDescending(path => new FileInfo(path).Length);
        Parallel.ForEach(tracks, options, path => EncodeTrack(path, args[1], args[2]));
    }
}
