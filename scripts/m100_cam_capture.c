#include <errno.h>
#include <fcntl.h>
#include <linux/media.h>
#include <linux/v4l2-mediabus.h>
#include <linux/v4l2-subdev.h>
#include <linux/videodev2.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <unistd.h>

#define W 1300
#define H 976

static int xioctl(int fd, unsigned long req, void *arg)
{
    int r;
    do { r = ioctl(fd, req, arg); } while (r == -1 && errno == EINTR);
    return r;
}

static int setup_media_link(void)
{
    int mfd = open("/dev/media0", O_RDWR);
    if (mfd < 0) { perror("open /dev/media0"); return -1; }

    struct media_entity_desc ent;
    uint32_t csi2a_id = 0, out_id = 0;
    for (uint32_t id = 0;;) {
        memset(&ent, 0, sizeof(ent));
        ent.id = id | MEDIA_ENT_ID_FLAG_NEXT;
        if (xioctl(mfd, MEDIA_IOC_ENUM_ENTITIES, &ent) < 0)
            break;
        id = ent.id;
        printf("Entity %u: '%s' pads=%u links=%u\n", ent.id, ent.name, ent.pads, ent.links);
        if (strcmp(ent.name, "OMAP4 ISS CSI2a") == 0)
            csi2a_id = ent.id;
        if (strcmp(ent.name, "OMAP4 ISS CSI2a output") == 0)
            out_id = ent.id;
    }

    if (!csi2a_id || !out_id) {
        fprintf(stderr, "Missing CSI2a (%u) or output (%u)\n", csi2a_id, out_id);
        close(mfd);
        return -1;
    }

    struct media_link_desc link;
    memset(&link, 0, sizeof(link));
    link.source.entity = csi2a_id;
    link.source.index = 1; /* CSI2_PAD_SOURCE */
    link.source.flags = MEDIA_PAD_FL_SOURCE;
    link.sink.entity = out_id;
    link.sink.index = 0;
    link.sink.flags = MEDIA_PAD_FL_SINK;
    link.flags = MEDIA_LNK_FL_ENABLED;

    if (xioctl(mfd, MEDIA_IOC_SETUP_LINK, &link) < 0) {
        perror("MEDIA_IOC_SETUP_LINK");
        close(mfd);
        return -1;
    }
    printf("Enabled link: CSI2a:1 -> CSI2a output:0\n");
    close(mfd);
    return 0;
}

static int set_subdev_fmt(const char *path, int pad)
{
    int fd = open(path, O_RDWR);
    if (fd < 0) { perror(path); return -1; }
    struct v4l2_subdev_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.which = V4L2_SUBDEV_FORMAT_ACTIVE;
    fmt.pad = pad;
    fmt.format.width = W;
    fmt.format.height = H;
    fmt.format.code = MEDIA_BUS_FMT_SBGGR10_1X10;
    fmt.format.field = V4L2_FIELD_NONE;
    if (xioctl(fd, VIDIOC_SUBDEV_S_FMT, &fmt) < 0) {
        perror("VIDIOC_SUBDEV_S_FMT");
        close(fd);
        return -1;
    }
    printf("%s pad %d -> %ux%u code=0x%x\n", path, pad,
           fmt.format.width, fmt.format.height, fmt.format.code);
    close(fd);
    return 0;
}

static void set_ctrl(const char *path, uint32_t id, int32_t val)
{
    int fd = open(path, O_RDWR);
    if (fd < 0) return;
    struct v4l2_control ctrl = { .id = id, .value = val };
    if (xioctl(fd, VIDIOC_S_CTRL, &ctrl) < 0)
        perror("VIDIOC_S_CTRL");
    else
        printf("%s ctrl 0x%x = %d\n", path, id, val);
    close(fd);
}

int main(int argc, char **argv)
{
    int test_pattern = (argc > 1) ? atoi(argv[1]) : 0;
    const char *out_file = (argc > 2) ? argv[2] : "/tmp/frame.raw";
    int nframes = (argc > 3) ? atoi(argv[3]) : 3;
    int focus = (argc > 4) ? atoi(argv[4]) : -1;

    if (setup_media_link() < 0) return 1;
    if (set_subdev_fmt("/dev/v4l-subdev5", 0) < 0) return 1;
    if (set_subdev_fmt("/dev/v4l-subdev0", 0) < 0) return 1;
    if (set_subdev_fmt("/dev/v4l-subdev0", 1) < 0) return 1;

    set_ctrl("/dev/v4l-subdev5", V4L2_CID_TEST_PATTERN, test_pattern);
    if (focus >= 0)
        set_ctrl("/dev/v4l-subdev6", V4L2_CID_FOCUS_ABSOLUTE, focus);

    int vfd = open("/dev/video0", O_RDWR | O_NONBLOCK);
    if (vfd < 0) { perror("open /dev/video0"); return 1; }

    struct v4l2_format vfmt;
    memset(&vfmt, 0, sizeof(vfmt));
    vfmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    vfmt.fmt.pix.width = W;
    vfmt.fmt.pix.height = H;
    vfmt.fmt.pix.pixelformat = V4L2_PIX_FMT_SBGGR10;
    vfmt.fmt.pix.field = V4L2_FIELD_NONE;
    if (xioctl(vfd, VIDIOC_S_FMT, &vfmt) < 0) {
        perror("VIDIOC_S_FMT");
        return 1;
    }
    printf("/dev/video0 fmt: %ux%u fourcc=0x%08x bpl=%u sizeimage=%u\n",
           vfmt.fmt.pix.width, vfmt.fmt.pix.height, vfmt.fmt.pix.pixelformat,
           vfmt.fmt.pix.bytesperline, vfmt.fmt.pix.sizeimage);

    struct v4l2_requestbuffers req;
    memset(&req, 0, sizeof(req));
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(vfd, VIDIOC_REQBUFS, &req) < 0) { perror("REQBUFS"); return 1; }
    printf("Allocated %u buffers\n", req.count);

    void *bufs[4];
    size_t lens[4];
    for (unsigned i = 0; i < req.count; i++) {
        struct v4l2_buffer b;
        memset(&b, 0, sizeof(b));
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = i;
        if (xioctl(vfd, VIDIOC_QUERYBUF, &b) < 0) { perror("QUERYBUF"); return 1; }
        lens[i] = b.length;
        bufs[i] = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, vfd, b.m.offset);
        if (bufs[i] == MAP_FAILED) { perror("mmap"); return 1; }
        if (xioctl(vfd, VIDIOC_QBUF, &b) < 0) { perror("QBUF"); return 1; }
    }

    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(vfd, VIDIOC_STREAMON, &type) < 0) { perror("STREAMON"); return 1; }
    printf("STREAMON OK! Waiting for %d frames...\n", nframes);

    for (int f = 0; f < nframes; f++) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(vfd, &fds);
        struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
        int r = select(vfd + 1, &fds, NULL, NULL, &tv);
        if (r <= 0) {
            fprintf(stderr, "select timeout/err on frame %d (r=%d errno=%d)\n", f, r, errno);
            break;
        }
        struct v4l2_buffer b;
        memset(&b, 0, sizeof(b));
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        if (xioctl(vfd, VIDIOC_DQBUF, &b) < 0) { perror("DQBUF"); break; }
        printf("Captured frame %d: index=%u bytesused=%u seq=%u\n", f, b.index, b.bytesused, b.sequence);
        if (f == nframes - 1) {
            FILE *fp = fopen(out_file, "wb");
            if (fp) {
                fwrite(bufs[b.index], 1, b.bytesused, fp);
                fclose(fp);
                printf("Saved %u bytes to %s\n", b.bytesused, out_file);
            }
        }
        xioctl(vfd, VIDIOC_QBUF, &b);
    }

    xioctl(vfd, VIDIOC_STREAMOFF, &type);
    for (unsigned i = 0; i < req.count; i++) munmap(bufs[i], lens[i]);
    close(vfd);
    return 0;
}
