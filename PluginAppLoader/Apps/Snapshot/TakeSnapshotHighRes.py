# --------------------------------------------
# --------------- DESCRIPTION ----------------
#
# Takes a snapshot image of the current view, optionally applying transparency to the background and keeping the region of interest.
#
# More information about the RoboDK API for Python here:
#     https://robodk.com/doc/en/RoboDK-API.html
#     https://robodk.com/doc/en/PythonAPI/index.html
#
# More information on RoboDK Apps here:
#     https://github.com/RoboDK/Plug-In-Interface/tree/master/PluginAppLoader
#
# --------------------------------------------

from robodk import robolink, robomath, robodialogs, roboapps

robolink.import_install("PIL", "pillow")
robolink.import_install("numpy")
from PIL import Image
import numpy as np
import datetime
import io

import Settings


def decode(bytes_img):
    """
    Decode an encoded image (PNG bytes from RoboDK) into an RGB or RGBA numpy array.
    """
    with Image.open(io.BytesIO(bytes_img)) as im:
        if im.mode not in ("RGB", "RGBA"):
            im = im.convert("RGBA" if "A" in im.getbands() else "RGB")
        return np.array(im)


def remove_background(img_black, img_white):
    """
    Takes the same RGB image with contrasting background (white vs. black) and returns a RGBA image with a transparent background.
    """
    img_transp = img_black.copy()

    # Assume two RGB or RGBA images
    if img_transp.shape[2] < 4:
        alpha = np.full(img_transp.shape[:2] + (1,), 255, dtype=img_transp.dtype)
        img_transp = np.concatenate((img_transp, alpha), axis=2)

    img_transp[:, :, 3] = 255 * (img_white[:, :, :3] - img_black[:, :, :3] != 255).any(axis=2)

    return img_transp


def move(img, top: int = 0, bottom: int = 0, left: int = 0, right: int = 0):
    """
    Move the image within the image, effectively adding transparent/white padding.
    """
    pad = ((top, bottom), (left, right)) + ((0, 0),) * (img.ndim - 2)
    return np.pad(img, pad, mode="constant", constant_values=0)


def bounding_box(img, invert=False, keep_ratio=False):
    """
    Returns an image corresponding to the bounding box of the non-zero (light) regions in the image.
    Set invert to true to use zero (dark) regions.
    If the image is completely empty, it will return the original image.
    """
    img_bw = np.copy(img)

    if len(img_bw.shape) != 2:
        if img_bw.shape[2] == 3:
            img_bw = (0.299 * img_bw[:, :, 0] + 0.587 * img_bw[:, :, 1] + 0.114 * img_bw[:, :, 2]).astype(np.uint8)
        else:
            img_bw = np.asarray(img_bw)[:, :, 3]  # Use the Alpha channel as a mask

    if invert:
        img_bw = (255 - img_bw)

    rows = np.flatnonzero(img_bw.any(axis=1))
    cols = np.flatnonzero(img_bw.any(axis=0))
    if rows.size == 0 or cols.size == 0:
        return img

    min_y, max_y = int(rows[0]), int(rows[-1]) + 1
    min_x, max_x = int(cols[0]), int(cols[-1]) + 1

    # Keep one pixel around the perimeter of the image (for padding)
    height, width = img.shape[:2]
    min_x, max_x = max(0, min_x - 1), min(width, max_x + 1)
    min_y, max_y = max(0, min_y - 1), min(height, max_y + 1)
    img_bb = img[min_y:max_y, min_x:max_x].copy()

    if not keep_ratio:
        return img_bb

    # Original image ratio
    height, width = img.shape[:2]
    desired_ratio = height / width

    # Current bounding box ratio
    hc, wc = (max_y - min_y), (max_x - min_x)
    current_ratio = hc / wc

    ratio_ratio = desired_ratio / current_ratio

    # Padding required
    top, bottom, left, right = 0, 0, 0, 0
    if ratio_ratio < 1:
        new_w = int(wc / ratio_ratio)
        padding = new_w - wc
        left = int(padding / 2)
        right = padding - left
    else:
        new_h = int(hc * ratio_ratio)
        padding = new_h - hc
        top = int(padding / 2)
        bottom = padding - top

    return move(img_bb, top, bottom, left, right)


def resize(img, height: int = -1, width: int = -1):
    """
    Resize up or down an image to the specified size, in pixels.
    """
    if (height, width) == img.shape[0:2] or height < 0 or width < 0:
        return img
    # Area averaging when shrinking (anti-aliased), bilinear when enlarging. Sharper filters (Lanczos, bicubic) ring on rendered edges.
    resampling = Image.Resampling.BOX if (width < img.shape[1] or height < img.shape[0]) else Image.Resampling.BILINEAR
    return np.array(Image.fromarray(img).resize((width, height), resample=resampling))


def Snapshot(RDK=None, S=None):
    """
    Takes a snapshot image of the current view, optionally applying transparency to the background and keeping the region of interest.
    """
    if RDK is None:
        RDK = robolink.Robolink()

    if S is None:
        S = Settings.Settings()
        S.Load(RDK)

    width, height = S.SNAPSHOT_SIZE

    anti_aliasing = max(1, S.SNAPSHOT_AA)
    while anti_aliasing > 1 and (width * anti_aliasing > S.SNAPSHOT_AA_MAX or height * anti_aliasing > S.SNAPSHOT_AA_MAX):
        anti_aliasing -= 1

    # Add temporary cameras at the view location
    RDK.Render(False)
    ref_cam = RDK.AddFrame('Snapshot Frame')
    ref_cam.setVisible(False)
    ref_cam.setPose(RDK.ViewPose().inv() * robomath.rotx(robomath.pi))
    RDK.Render(True)

    cam_params = f"SNAPSHOT={width*anti_aliasing}x{height*anti_aliasing} SIZE={width}x{height} FOV={S.SNAPSHOT_FOV} FAR_LENGTH=100000 MINIMIZED"

    img = None

    if S.SNAPSHOT_REMOVE_BG:

        # Get a black background image
        cam_item_black = RDK.Cam2D_Add(ref_cam, cam_params + " BG_COLOR=black")
        cam_item_black.setName('Snapshot Camera (Black)')
        black = decode(RDK.Cam2D_Snapshot('', cam_item_black))
        cam_item_black.Delete()

        # Get a white background image
        cam_item_white = RDK.Cam2D_Add(ref_cam, cam_params + " BG_COLOR=white")
        cam_item_white.setName('Snapshot Camera (White)')
        white = decode(RDK.Cam2D_Snapshot('', cam_item_white))
        cam_item_white.Delete()

        # Filter out the background
        img = remove_background(black, white)

        # Only keep the region of interest
        if S.SNAPSHOT_ZOOM_TO_FIT:
            img = bounding_box(img, keep_ratio=True)

    else:
        # Get a default image
        cam_item_default = RDK.Cam2D_Add(ref_cam, cam_params)
        cam_item_default.setName('Snapshot Camera (Default)')
        img = decode(RDK.Cam2D_Snapshot('', cam_item_default))
        cam_item_default.Delete()

    # Remove temporary items
    ref_cam.Delete()

    # Resize
    img = resize(img, height, width)

    # Prompt to save
    date_str = datetime.datetime.now().strftime("%H-%M-%S")
    path_rdk = RDK.getParam('PATH_OPENSTATION')
    file_name = "RoboDK-Screenshot-HQ-" + date_str + ".png"

    file_path = robodialogs.getSaveFileName(path_preference=path_rdk, strfile=file_name, defaultextension='.png', filetypes=[("PNG files", "*.png")])
    if not file_path:
        return

    try:
        Image.fromarray(img).save(file_path, format="PNG", compress_level=int(S.SNAPSHOT_COMPRESSION[1][S.SNAPSHOT_COMPRESSION[0]]))
    except (OSError, ValueError) as e:
        RDK.ShowMessage("Snapshot save failed: " + file_path + "\n" + str(e), False)
        return

    RDK.ShowMessage("Snapshot saved: " + file_path, False)


def runmain():
    """
    Entrypoint of this action when it is executed on its own or interacted with in RoboDK.
    Important: Use the function name 'runmain()' if you want to compile this action.
    """

    if roboapps.Unchecked():
        roboapps.Exit()
    else:
        Snapshot()


if __name__ == '__main__':
    runmain()
