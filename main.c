#include "miniaudio.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define FORMAT ma_format_s16
#define SAMPLE_RATE 48000
#define CHANNELS 1
#define SAMPLE_SIZE 2
#define FRAME_SIZE (CHANNELS * SAMPLE_SIZE)
#define PAYLOAD_FRAME_COUNT 512
#define PAYLOAD_SIZE (PAYLOAD_FRAME_COUNT * FRAME_SIZE)

void capture_data_callback(ma_device *device, void *output, const void *input, ma_uint32 frame_count)
{
    (void)output;
    ma_pcm_rb *rb = (ma_pcm_rb*)device->pUserData;
    ma_uint32 frame_size = ma_pcm_rb_get_channels(rb) * ma_get_bytes_per_sample(ma_pcm_rb_get_format(rb));
    // frame_count is number of requested frames and size_in_frames will return how many were
    // aquired from the ring buffer
    ma_uint32 size_in_frames = frame_count;
    void *write_buffer;

    ma_pcm_rb_acquire_write(rb, &size_in_frames, &write_buffer);
    memcpy(write_buffer, input, frame_size * size_in_frames);
    ma_pcm_rb_commit_write(rb, size_in_frames);
}

void playback_data_callback(ma_device *device, void *output, const void *input, ma_uint32 frame_count)
{
    (void)input;
    ma_pcm_rb *rb = (ma_pcm_rb*)device->pUserData;
    ma_uint32 frame_size = ma_pcm_rb_get_channels(rb) * ma_get_bytes_per_sample(ma_pcm_rb_get_format(rb));
    ma_uint32 size_in_frames = frame_count;
    void *read_buffer;

    ma_pcm_rb_acquire_read(rb, &size_in_frames, &read_buffer);
    memcpy(output, read_buffer, frame_size * size_in_frames);
    ma_pcm_rb_commit_read(rb, size_in_frames);
}

int tcall_send(void)
{
    ma_result result;
    ma_device_config in_config, out_config;
    ma_device input_device, output_device;
    ma_pcm_rb ring_buffer;
    unsigned char buf[PAYLOAD_SIZE];

    // Input device
    in_config = ma_device_config_init(ma_device_type_capture);
    in_config.capture.format   = FORMAT;
    in_config.capture.channels = CHANNELS;
    in_config.sampleRate       = SAMPLE_RATE;
    in_config.dataCallback     = capture_data_callback;
    in_config.pUserData        = &ring_buffer;

    result = ma_device_init(NULL, &in_config, &input_device);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize capture device.\n");
        return 1;
    }

    // Output device
    out_config = ma_device_config_init(ma_device_type_playback);
    out_config.playback.format   = FORMAT;
    out_config.playback.channels = CHANNELS;
    out_config.sampleRate        = SAMPLE_RATE;
    out_config.dataCallback      = playback_data_callback;
    out_config.pUserData         = &ring_buffer;
    result = ma_device_init(NULL, &out_config, &output_device);

    if (result != MA_SUCCESS) {
        printf("Failed to initialize playback device.\n");
        return 1;
    }

    // Give the buffer 1 second of data
    ma_uint32 buffer_size = 2 * ma_get_bytes_per_sample(input_device.capture.format) * (input_device.sampleRate * input_device.capture.channels);
    printf("Audio buffer size %uKB\n", buffer_size / 1024);
    result = ma_pcm_rb_init(input_device.capture.format, input_device.capture.channels, buffer_size, NULL, NULL,
            &ring_buffer);
    if (result != MA_SUCCESS) {
        printf("Could not init ring buffer: %s\n", ma_result_description(result));
        return 1;
    }

    result = ma_device_start(&input_device);
    if (result != MA_SUCCESS) {
        ma_device_uninit(&input_device);
        printf("Failed to start capture device.\n");
        return 1;
    }

    // result = ma_device_start(&output_device);
    // if (result != MA_SUCCESS) {
    //     ma_device_uninit(&output_device);
    //     printf("Failed to start playback device.\n");
    //     return 1;
    // }

    struct sockaddr_in server_addr = {0};
    int sockfd;

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    server_addr.sin_port = 6969;

    sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    printf("Sending...\n");
    for (;;) {
        void *read_buffer;
        ma_uint32 size_in_frames = PAYLOAD_FRAME_COUNT;
        ma_pcm_rb_acquire_read(&ring_buffer, &size_in_frames, &read_buffer);
        size_t nbytes = FRAME_SIZE * size_in_frames;
        memcpy(buf, read_buffer, nbytes);
        ma_pcm_rb_commit_read(&ring_buffer, size_in_frames);

        sendto(sockfd, buf, nbytes, 0, (struct sockaddr*)&server_addr, sizeof(server_addr));
    }

    ma_device_uninit(&input_device);
    ma_device_uninit(&output_device);

    return 0;
}

int tcall_receive(void)
{
    ma_result result;
    ma_device_config in_config, out_config;
    ma_device input_device, output_device;
    ma_pcm_rb ring_buffer;
    unsigned char buf[PAYLOAD_SIZE];

    // Input device
    in_config = ma_device_config_init(ma_device_type_capture);
    in_config.capture.format   = FORMAT;
    in_config.capture.channels = CHANNELS;
    in_config.sampleRate       = SAMPLE_RATE;
    in_config.dataCallback     = capture_data_callback;
    in_config.pUserData        = &ring_buffer;

    result = ma_device_init(NULL, &in_config, &input_device);
    if (result != MA_SUCCESS) {
        printf("Failed to initialize capture device.\n");
        return 1;
    }

    // Output device
    out_config = ma_device_config_init(ma_device_type_playback);
    out_config.playback.format   = FORMAT;
    out_config.playback.channels = CHANNELS;
    out_config.sampleRate        = SAMPLE_RATE;
    out_config.dataCallback      = playback_data_callback;
    out_config.pUserData         = &ring_buffer;
    result = ma_device_init(NULL, &out_config, &output_device);

    ma_device_set_master_volume(&output_device, 1.5f);

    if (result != MA_SUCCESS) {
        printf("Failed to initialize playback device.\n");
        return 1;
    }

    // Give the buffer 1 second of data
    ma_uint32 buffer_size = 2 * ma_get_bytes_per_sample(input_device.capture.format) * (input_device.sampleRate * input_device.capture.channels);
    printf("Audio buffer size %uKB\n", buffer_size / 1024);
    result = ma_pcm_rb_init(input_device.capture.format, input_device.capture.channels, buffer_size, NULL, NULL,
            &ring_buffer);
    if (result != MA_SUCCESS) {
        printf("Could not init ring buffer: %s\n", ma_result_description(result));
        return 1;
    }

    // result = ma_device_start(&input_device);
    // if (result != MA_SUCCESS) {
    //     ma_device_uninit(&input_device);
    //     printf("Failed to start capture device.\n");
    //     return 1;
    // }

    result = ma_device_start(&output_device);
    if (result != MA_SUCCESS) {
        ma_device_uninit(&output_device);
        printf("Failed to start playback device.\n");
        return 1;
    }

    // setup sockets
    struct sockaddr_in server_addr = {0}, client_addr = {0};
    int sockfd;
    socklen_t client_addr_size = sizeof(client_addr);

    // UDP socket
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = 6969;

    // bind server address to socket
    bind(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr));

    printf("Receiving...\n");
    for (;;) {
        int n = recvfrom(sockfd, buf, sizeof(buf), 0, (struct sockaddr*)&client_addr, &client_addr_size);

        void *write_buffer;
        ma_uint32 size_in_frames = n / (SAMPLE_SIZE * CHANNELS);
        ma_pcm_rb_acquire_write(&ring_buffer, &size_in_frames, &write_buffer);
        memcpy(write_buffer, buf, FRAME_SIZE * size_in_frames);
        ma_pcm_rb_commit_write(&ring_buffer, size_in_frames);
    }

    ma_device_uninit(&input_device);
    ma_device_uninit(&output_device);

    return 0;
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        printf("usage: tcall <send|receive>");
        return 1;
    } else {
        if (strcmp(argv[1], "send") == 0) {
            return tcall_send();
        } else if (strcmp(argv[1], "receive") == 0) {
            return tcall_receive();
        } else {
            printf("usage: tcall <send|receive>");
            return 1;
        }
    }
}
